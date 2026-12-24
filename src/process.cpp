// 子进程执行（命名空间 stdx::process）。
//
// 无第三方库实现：Windows 使用 CreateProcessW / 精确句柄继承，
// POSIX 使用 fork + execvp + 错误管道。保留 stdx/process.h 的接口与语义：
// 可执行文件查找、环境变量追加、PATH 追加、输出编码转换。
// 启动失败原因写入 stdx::get_error()（UTF-8，thread_local）。

#include "stdx/process.h"

#include "stdx/encoding.h"
#include "stdx/error.h"
#include "stdx/platform.h"
#include "win_error.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if defined(STDX_OS_WINDOWS)
#  ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#  define NOMINMAX
#  endif
#  ifndef _WIN32_WINNT
#  define _WIN32_WINNT 0x0601
#  endif
#  include <windows.h>
#  include <cwchar>
#else
#  include <cstdlib>
#  include <dirent.h>
#  include <fcntl.h>
#  include <signal.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <unistd.h>
#endif

namespace stdx::process {

namespace {

constexpr std::size_t kBufferSize = 64 * 1024;

void log_error(const std::string& msg)
{
    detail::set_error(encoding::auto_to_utf8(msg));
}

/// 读取管道/回调集合。out_chunk 与 err_chunk 由各自的读取线程调用，
/// 因此实现者需保证各自状态线程私有，跨流共享状态需自行加锁。
struct OutputCallbacks {
    std::function<void(const char*, std::size_t)> out_chunk;
    std::function<void(const char*, std::size_t)> err_chunk;
    std::function<void()> out_eof;
    std::function<void()> err_eof;
};

/// 跨 read 块按 '\n' 拼行，转 UTF-8 后写 sink：
/// 完整行去掉行尾 '\r' 并补 '\n'（空行不丢）；EOF 时残留的不完整行原样输出、不补 '\n'。
class LineEmitter {
public:
    LineEmitter(FILE* sink, std::mutex& write_mutex) : sink_(sink), write_mutex_(write_mutex) {}

    void feed(const char* data, std::size_t size)
    {
        pending_.append(data, size);
        std::size_t pos = 0;
        std::size_t found;
        while ((found = pending_.find('\n', pos)) != std::string::npos) {
            std::string line = pending_.substr(pos, found - pos);
            pos = found + 1;
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            const std::string u8line = encoding::auto_to_utf8(line);
            {
                std::lock_guard<std::mutex> lock(write_mutex_);
                if (!u8line.empty()) {
                    std::fwrite(u8line.data(), 1, u8line.size(), sink_);
                }
                std::fwrite("\n", 1, 1, sink_);
            }
        }
        pending_.erase(0, pos);
    }

    void finish()
    {
        if (!pending_.empty()) {
            if (pending_.back() == '\r') {
                pending_.pop_back();
            }
            const std::string u8line = encoding::auto_to_utf8(pending_);
            std::lock_guard<std::mutex> lock(write_mutex_);
            if (!u8line.empty()) {
                std::fwrite(u8line.data(), 1, u8line.size(), sink_);
            }
        }
        pending_.clear();
    }

private:
    FILE* sink_;
    std::mutex& write_mutex_;
    std::string pending_;
};

#ifdef STDX_OS_WINDOWS

struct unique_handle {
    HANDLE h = nullptr;
    unique_handle() = default;
    explicit unique_handle(HANDLE v) : h(v) {}
    unique_handle(const unique_handle&) = delete;
    unique_handle& operator=(const unique_handle&) = delete;
    unique_handle(unique_handle&& o) noexcept : h(o.h) { o.h = nullptr; }
    unique_handle& operator=(unique_handle&& o) noexcept {
        if (this != &o) { reset(); h = o.h; o.h = nullptr; }
        return *this;
    }
    ~unique_handle() { reset(); }
    void reset(HANDLE v = nullptr) {
        if (h && h != INVALID_HANDLE_VALUE) ::CloseHandle(h);
        h = v;
    }
    HANDLE get() const { return h; }
    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
};

std::wstring utf8_to_wide(std::string_view s, std::string* err)
{
    if (s.empty()) {
        return {};
    }
    if (s.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        *err = "参数过长，无法转换为 UTF-16";
        return {};
    }
    const int n = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                        s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) {
        *err = "无效的 UTF-8 字符串";
        return {};
    }
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(),
                              static_cast<int>(s.size()), out.data(), n) != n) {
        *err = "UTF-8 转 UTF-16 失败";
        return {};
    }
    return out;
}

bool iequals(std::wstring_view a, std::wstring_view b)
{
    return a.size() == b.size() &&
           ::CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
                                  b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

/// Windows 命令行转义（MSVCRT / CommandLineToArgvW 规则）：
/// 空参数或含空格/Tab 时加引号；引号前反斜杠加倍，引号转义为 \"；
/// 仅在被引号包裹时才加倍末尾连续反斜杠（未加引号时末尾反斜杠按字面保留）。
std::wstring escape_argv(std::wstring_view ws)
{
    const bool needs_quotes =
        ws.empty() || ws.find_first_of(L" \t") != std::wstring_view::npos;
    std::wstring out;
    out.reserve(ws.size() + 4);
    if (needs_quotes) {
        out.push_back(L'"');
    }
    if (ws.empty()) {
        out.push_back(L'"');
        return out;
    }
    for (std::size_t i = 0; i < ws.size();) {
        const wchar_t c = ws[i];
        if (c == L'"') {
            out.push_back(L'\\');
            out.push_back(L'"');
            ++i;
        } else if (c == L'\\') {
            std::size_t j = i;
            while (j < ws.size() && ws[j] == L'\\') {
                ++j;
            }
            const bool before_quote = (j < ws.size() && ws[j] == L'"');
            const bool before_closing_quote = (j == ws.size() && needs_quotes);
            const std::size_t count = j - i;
            out.append(before_quote || before_closing_quote ? count * 2 : count, L'\\');
            i = j;
        } else {
            out.push_back(c);
            ++i;
        }
    }
    if (needs_quotes) {
        out.push_back(L'"');
    }
    return out;
}

std::vector<std::wstring> split_semicolon(std::wstring_view s)
{
    std::vector<std::wstring> out;
    std::size_t start = 0;
    while (start <= s.size()) {
        std::size_t pos = s.find(L';', start);
        if (pos == std::wstring_view::npos) {
            pos = s.size();
        }
        if (pos > start) {
            std::wstring_view item = s.substr(start, pos - start);
            // PATH 条目偶尔被安装器加上引号，剥离后再拼接
            if (item.size() >= 2 && item.front() == L'"' && item.back() == L'"') {
                item.remove_prefix(1);
                item.remove_suffix(1);
            }
            if (!item.empty()) {
                out.emplace_back(item);
            }
        }
        start = pos + 1;
    }
    return out;
}

struct NativeEnv {
    // 系统环境变量原样以 wchar_t 拷贝，不做宽窄转换，
    // 避免系统环境含非法 UTF-16 序列时抛异常。
    std::vector<std::pair<std::wstring, std::wstring>> vars;
    std::vector<wchar_t> block;   // 空表示直接继承父环境
};

std::vector<std::pair<std::wstring, std::wstring>> parse_env_block(const wchar_t* block)
{
    std::vector<std::pair<std::wstring, std::wstring>> out;
    if (!block) {
        return out;
    }
    for (const wchar_t* p = block; *p;) {
        const wchar_t* eq = std::wcschr(p, L'=');
        if (!eq) {
            break;
        }
        const wchar_t* end = p;
        while (*end) {
            ++end;
        }
        out.emplace_back(std::wstring(p, eq), std::wstring(eq + 1, end));
        p = end + 1;
    }
    return out;
}

const std::wstring* find_env(const NativeEnv& env, std::wstring_view key)
{
    for (const auto& kv : env.vars) {
        if (iequals(kv.first, key)) {
            return &kv.second;
        }
    }
    return nullptr;
}

NativeEnv build_env(const EnvMap& env, const std::vector<std::string>& append_path, std::string* err)
{
    NativeEnv native;
    const wchar_t* parent = ::GetEnvironmentStringsW();
    if (!parent) {
        *err = detail::win_error_message(::GetLastError());
        return native;
    }
    native.vars = parse_env_block(parent);
    ::FreeEnvironmentStringsW(const_cast<wchar_t*>(parent));

    if (!append_path.empty()) {
        std::wstring path_val;
        if (const std::wstring* cur = find_env(native, L"Path")) {
            path_val = *cur;
        }
        std::wstring extra;
        for (const auto& p : append_path) {
            const std::wstring wp = utf8_to_wide(p, err);
            if (!err->empty()) {
                return {};
            }
            extra.push_back(L';');
            extra += wp;
        }
        if (auto it = std::find_if(native.vars.begin(), native.vars.end(),
                                   [](const auto& kv) { return iequals(kv.first, L"Path"); });
            it != native.vars.end()) {
            it->second += extra;
        } else {
            native.vars.emplace_back(L"Path", path_val + extra);
        }
    }

    for (const auto& [key, value] : env) {
        if (key.empty() || key.find('=') != std::string::npos) {
            continue;
        }
        const std::wstring wk = utf8_to_wide(key, err);
        if (!err->empty()) {
            return {};
        }
        const std::wstring wv = utf8_to_wide(value, err);
        if (!err->empty()) {
            return {};
        }
        auto it = std::find_if(native.vars.begin(), native.vars.end(),
                               [&](const auto& kv) { return iequals(kv.first, wk); });
        if (it != native.vars.end()) {
            it->second = wv;
        } else {
            native.vars.emplace_back(wk, wv);
        }
    }

    std::wstring block;
    for (const auto& kv : native.vars) {
        block += kv.first;
        block.push_back(L'=');
        block += kv.second;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    native.block.assign(block.begin(), block.end());
    return native;
}

bool is_absolute_path(const std::wstring& p)
{
    if (p.size() >= 3 && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/') &&
        ((p[0] >= L'A' && p[0] <= L'Z') || (p[0] >= L'a' && p[0] <= L'z'))) {
        return true;
    }
    return p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\';
}

std::wstring join_path(const std::wstring& dir, const std::wstring& name)
{
    if (dir.empty()) {
        return name;
    }
    return (dir.back() == L'\\' || dir.back() == L'/') ? dir + name : dir + L'\\' + name;
}

bool is_regular_file(const std::wstring& p)
{
    const DWORD attr = ::GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

/// 绝对路径直接用；否则按构建出的环境在 PATH 中查找（含 append_path）。
std::wstring resolve_exe(const std::string& exe, const NativeEnv& env, std::string* err)
{
    std::wstring wide = utf8_to_wide(exe, err);
    if (!err->empty()) {
        return {};
    }
    if (wide.empty()) {
        *err = "可执行文件名为空";
        return {};
    }
    std::replace(wide.begin(), wide.end(), L'/', L'\\');
    if (is_absolute_path(wide)) {
        return wide;
    }
    if (wide.find(L'\\') != std::wstring::npos) {
        // 含路径分隔符：按父进程 cwd 解析
        if (is_regular_file(wide)) {
            std::wstring full(MAX_PATH, L'\0');
            const DWORD n = ::GetFullPathNameW(wide.c_str(), static_cast<DWORD>(full.size()),
                                               full.data(), nullptr);
            if (n > 0 && n < full.size()) {
                full.resize(n);
                return full;
            }
        }
        return wide;   // 交给 CreateProcessW 报告错误
    }

    std::wstring path_env;
    if (const std::wstring* p = find_env(env, L"Path")) {
        path_env = *p;
    }
    std::wstring ext_env;
    if (const std::wstring* p = find_env(env, L"PATHEXT")) {
        ext_env = *p;
    }
    std::vector<std::wstring> exts = split_semicolon(ext_env);
    if (exts.empty()) {
        exts = {L".EXE", L".COM", L".BAT", L".CMD"};
    }

    const bool has_ext = wide.find(L'.') != std::wstring::npos;
    for (const auto& dir : split_semicolon(path_env)) {
        if (has_ext) {
            std::wstring candidate = join_path(dir, wide);
            if (is_regular_file(candidate)) {
                return candidate;
            }
        } else {
            for (const auto& ext : exts) {
                std::wstring candidate = join_path(dir, wide + ext);
                if (is_regular_file(candidate)) {
                    return candidate;
                }
            }
        }
    }
    *err = "在 PATH 中找不到可执行文件: " + exe;
    return {};
}

/// 复制一个可继承的标准句柄；无效时退回可继承的 NUL 句柄，
/// 保证子进程 stdin/stdout/stderr 不会拿到 nullptr。
unique_handle duplicate_std_handle(DWORD std_id)
{
    HANDLE src = ::GetStdHandle(std_id);
    if (src && src != INVALID_HANDLE_VALUE && src != nullptr) {
        HANDLE dup = nullptr;
        if (::DuplicateHandle(::GetCurrentProcess(), src, ::GetCurrentProcess(), &dup,
                              0, TRUE, DUPLICATE_SAME_ACCESS)) {
            return unique_handle(dup);
        }
    }
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    return unique_handle(::CreateFileW(L"NUL", GENERIC_READ,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
}

void reader_thread(HANDLE h, const std::function<void(const char*, std::size_t)>& cb)
{
    std::vector<char> buf(kBufferSize);
    for (;;) {
        DWORD n = 0;
        if (!::ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &n, nullptr) || n == 0) {
            break;
        }
        if (cb) {
            cb(buf.data(), n);
        }
    }
}

int execute(const std::string& exe, const std::vector<std::string>& args,
            const std::string& start_dir, const EnvMap& env,
            const std::vector<std::string>& append_path, bool inherit_stdio,
            const OutputCallbacks& cb)
{
    clear_error();
    std::string err;
    NativeEnv native_env = build_env(env, append_path, &err);
    if (!err.empty()) {
        log_error(err);
        return -1;
    }
    const std::wstring app = resolve_exe(exe, native_env, &err);
    if (!err.empty()) {
        log_error(err);
        return -1;
    }

    std::wstring cmdline = escape_argv(app);
    for (const auto& a : args) {
        const std::wstring wa = utf8_to_wide(a, &err);
        if (!err.empty()) {
            log_error(err);
            return -1;
        }
        cmdline.push_back(L' ');
        cmdline += escape_argv(wa);
    }
    std::vector<wchar_t> cmdline_buf(cmdline.begin(), cmdline.end());
    cmdline_buf.push_back(L'\0');

    const std::wstring cwd_w = utf8_to_wide(start_dir, &err);
    if (!err.empty()) {
        log_error(err);
        return -1;
    }

    unique_handle out_r, out_w, err_r, err_w;
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    if (!inherit_stdio) {
        HANDLE r = nullptr, w = nullptr;
        if (!::CreatePipe(&r, &w, &sa, 0)) {
            log_error(detail::win_error_message(::GetLastError()));
            return -1;
        }
        out_r.reset(r);
        out_w.reset(w);
        if (!::SetHandleInformation(out_r.get(), HANDLE_FLAG_INHERIT, 0)) {
            log_error(detail::win_error_message(::GetLastError()));
            return -1;
        }

        if (!::CreatePipe(&r, &w, &sa, 0)) {
            log_error(detail::win_error_message(::GetLastError()));
            return -1;
        }
        err_r.reset(r);
        err_w.reset(w);
        if (!::SetHandleInformation(err_r.get(), HANDLE_FLAG_INHERIT, 0)) {
            log_error(detail::win_error_message(::GetLastError()));
            return -1;
        }
    }

    unique_handle stdin_dup = duplicate_std_handle(STD_INPUT_HANDLE);
    if (!stdin_dup) {
        log_error("无法获得可继承的 stdin 句柄：" + detail::win_error_message(::GetLastError()));
        return -1;
    }
    unique_handle stdout_dup, stderr_dup;
    std::vector<HANDLE> inherited = {stdin_dup.get()};
    HANDLE h_out = nullptr, h_err = nullptr;
    if (inherit_stdio) {
        stdout_dup = duplicate_std_handle(STD_OUTPUT_HANDLE);
        stderr_dup = duplicate_std_handle(STD_ERROR_HANDLE);
        if (!stdout_dup || !stderr_dup) {
            log_error("无法获得可继承的标准输出句柄：" + detail::win_error_message(::GetLastError()));
            return -1;
        }
        h_out = stdout_dup.get();
        h_err = stderr_dup.get();
    } else {
        h_out = out_w.get();
        h_err = err_w.get();
    }
    inherited.push_back(h_out);
    inherited.push_back(h_err);

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = stdin_dup.get();
    si.StartupInfo.hStdOutput = h_out;
    si.StartupInfo.hStdError = h_err;

    SIZE_T attr_size = 0;
    if (!::InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size) &&
        ::GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
        log_error(detail::win_error_message(::GetLastError()));
        return -1;
    }
    std::vector<std::byte> attr_storage(attr_size);
    auto* attr_list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_storage.data());
    if (!::InitializeProcThreadAttributeList(attr_list, 1, 0, &attr_size)) {
        log_error(detail::win_error_message(::GetLastError()));
        return -1;
    }
    struct attr_guard {
        LPPROC_THREAD_ATTRIBUTE_LIST p;
        ~attr_guard() { if (p) ::DeleteProcThreadAttributeList(p); }
    } guard{attr_list};

    if (!::UpdateProcThreadAttribute(attr_list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                     inherited.data(), inherited.size() * sizeof(HANDLE),
                                     nullptr, nullptr)) {
        log_error(detail::win_error_message(::GetLastError()));
        return -1;
    }
    si.lpAttributeList = attr_list;

    PROCESS_INFORMATION pi{};
    const BOOL ok = ::CreateProcessW(
        app.c_str(), cmdline_buf.data(), nullptr, nullptr, TRUE,
        CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
        native_env.block.empty() ? nullptr : native_env.block.data(),
        cwd_w.empty() ? nullptr : cwd_w.c_str(), &si.StartupInfo, &pi);
    if (!ok) {
        log_error(detail::win_error_message(::GetLastError()));
        return -1;
    }
    unique_handle process(pi.hProcess);
    unique_handle thread(pi.hThread);
    out_w.reset();
    err_w.reset();
    stdin_dup.reset();
    stdout_dup.reset();
    stderr_dup.reset();

    std::thread out_thread, err_thread;
    if (!inherit_stdio) {
        out_thread = std::thread(reader_thread, out_r.get(), std::cref(cb.out_chunk));
        err_thread = std::thread(reader_thread, err_r.get(), std::cref(cb.err_chunk));
    }

    const DWORD wait_result = ::WaitForSingleObject(process.get(), INFINITE);
    if (wait_result == WAIT_FAILED) {
        log_error("WaitForSingleObject 失败：" + detail::win_error_message(::GetLastError()));
    }
    if (out_thread.joinable()) {
        out_thread.join();
        if (cb.out_eof) cb.out_eof();
    }
    if (err_thread.joinable()) {
        err_thread.join();
        if (cb.err_eof) cb.err_eof();
    }

    DWORD code = 0;
    if (!::GetExitCodeProcess(process.get(), &code)) {
        log_error(detail::win_error_message(::GetLastError()));
        return -1;
    }
    return static_cast<int>(code);
}

#else   // !STDX_OS_WINDOWS

void set_cloexec(int fd)
{
    const int flags = ::fcntl(fd, F_GETFD);
    if (flags >= 0) {
        ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
    }
}

bool write_all(int fd, const void* data, std::size_t size)
{
    const char* p = static_cast<const char*>(data);
    while (size > 0) {
        const ssize_t n = ::write(fd, p, size);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        p += n;
        size -= static_cast<std::size_t>(n);
    }
    return true;
}

/// fork 前预扫描已打开的 fd；子进程只调用 async-signal-safe 的 close()，
/// 避免在 fork 后调用 opendir/malloc 造成死锁。
std::vector<int> collect_open_fds()
{
    std::vector<int> fds;
#ifdef __linux__
    if (DIR* dir = ::opendir("/proc/self/fd")) {
        while (struct dirent* ent = ::readdir(dir)) {
            if (ent->d_name[0] == '.') continue;
            char* end = nullptr;
            const long v = std::strtol(ent->d_name, &end, 10);
            if (end && *end == '\0' && v > 2) {
                fds.push_back(static_cast<int>(v));
            }
        }
        ::closedir(dir);
        return fds;
    }
#endif
    long max_fd = ::sysconf(_SC_OPEN_MAX);
    if (max_fd < 0 || max_fd > 4096) {
        max_fd = 4096;
    }
    for (int fd = 3; fd < max_fd; ++fd) {
        fds.push_back(fd);
    }
    return fds;
}

std::vector<std::pair<std::string, std::string>> build_env_overrides(
    const EnvMap& env, const std::vector<std::string>& append_path)
{
    std::vector<std::pair<std::string, std::string>> overrides;
    for (const auto& kv : env) {
        if (!kv.first.empty() && kv.first.find('=') == std::string::npos) {
            overrides.emplace_back(kv.first, kv.second);
        }
    }
    if (!append_path.empty()) {
        // 与 Windows 一致：env 里显式指定的 PATH 优先，否则追加到父 PATH 末尾
        auto it = std::find_if(overrides.begin(), overrides.end(),
                               [](const auto& kv) { return kv.first == "PATH"; });
        if (it == overrides.end()) {
            std::string path = std::getenv("PATH") ? std::getenv("PATH") : "";
            for (const auto& p : append_path) {
                if (!path.empty()) path.push_back(':');
                path += p;
            }
            overrides.emplace_back("PATH", std::move(path));
        }
    }
    return overrides;
}

void reader_thread(int fd, const std::function<void(const char*, std::size_t)>& cb)
{
    std::vector<char> buf(kBufferSize);
    for (;;) {
        const ssize_t n = ::read(fd, buf.data(), buf.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) break;
        if (cb) {
            cb(buf.data(), static_cast<std::size_t>(n));
        }
    }
}

void reap_child(pid_t pid, int& status)
{
    while (::waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            status = -1;
            return;
        }
    }
}

int execute(const std::string& exe, const std::vector<std::string>& args,
            const std::string& start_dir, const EnvMap& env,
            const std::vector<std::string>& append_path, bool inherit_stdio,
            const OutputCallbacks& cb)
{
    clear_error();
    int out_p[2] = {-1, -1};
    int err_p[2] = {-1, -1};
    int errpipe[2] = {-1, -1};
    if (!inherit_stdio) {
        if (::pipe(out_p) != 0) {
            log_error(std::strerror(errno));
            return -1;
        }
        set_cloexec(out_p[0]);
        if (::pipe(err_p) != 0) {
            log_error(std::strerror(errno));
            ::close(out_p[0]); ::close(out_p[1]);
            return -1;
        }
        set_cloexec(err_p[0]);
    }
    if (::pipe(errpipe) != 0) {
        log_error(std::strerror(errno));
        ::close(out_p[0]); ::close(out_p[1]);
        ::close(err_p[0]); ::close(err_p[1]);
        return -1;
    }
    set_cloexec(errpipe[0]);
    set_cloexec(errpipe[1]);

    const std::vector<int> open_fds = collect_open_fds();
    std::vector<char*> argv;
    argv.reserve(args.size() + 2);
    argv.push_back(const_cast<char*>(exe.c_str()));
    for (const auto& a : args) {
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);
    const auto env_overrides = build_env_overrides(env, append_path);

    const pid_t pid = ::fork();
    if (pid < 0) {
        std::string msg = std::strerror(errno);
        ::close(out_p[0]); ::close(out_p[1]);
        ::close(err_p[0]); ::close(err_p[1]);
        ::close(errpipe[0]); ::close(errpipe[1]);
        log_error(msg);
        return -1;
    }

    if (pid == 0) {
        if (!inherit_stdio) {
            ::dup2(out_p[1], STDOUT_FILENO);
            ::dup2(err_p[1], STDERR_FILENO);
        }
        ::close(out_p[0]); ::close(out_p[1]);
        ::close(err_p[0]); ::close(err_p[1]);
        ::close(errpipe[0]);
        for (int fd : open_fds) {
            if (fd != errpipe[1]) {
                ::close(fd);
            }
        }
        if (!start_dir.empty() && start_dir != "." && ::chdir(start_dir.c_str()) != 0) {
            const int e = errno;
            write_all(errpipe[1], &e, sizeof(e));
            ::_exit(127);
        }
        for (const auto& kv : env_overrides) {
            if (::setenv(kv.first.c_str(), kv.second.c_str(), 1) != 0) {
                const int e = errno;
                write_all(errpipe[1], &e, sizeof(e));
                ::_exit(127);
            }
        }
        // execvp 按子进程当前 PATH 查找，自然包含 append_path 与环境覆盖
        ::execvp(exe.c_str(), argv.data());
        const int e = errno;
        write_all(errpipe[1], &e, sizeof(e));
        ::_exit(127);
    }

    ::close(out_p[1]);
    ::close(err_p[1]);
    ::close(errpipe[1]);

    int child_errno = 0;
    std::size_t got = 0;
    while (got < sizeof(child_errno)) {
        const ssize_t n = ::read(errpipe[0],
                                 reinterpret_cast<char*>(&child_errno) + got,
                                 sizeof(child_errno) - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) break;
        got += static_cast<std::size_t>(n);
    }
    ::close(errpipe[0]);

    if (got == sizeof(child_errno)) {
        int status = 0;
        reap_child(pid, status);
        if (!inherit_stdio) {
            ::close(out_p[0]); ::close(err_p[0]);
        }
        log_error(std::strerror(child_errno));
        return -1;
    }

    std::thread out_thread, err_thread;
    if (!inherit_stdio) {
        out_thread = std::thread(reader_thread, out_p[0], std::cref(cb.out_chunk));
        err_thread = std::thread(reader_thread, err_p[0], std::cref(cb.err_chunk));
    }

    int status = 0;
    reap_child(pid, status);
    if (out_thread.joinable()) {
        out_thread.join();
        if (cb.out_eof) cb.out_eof();
    }
    if (err_thread.joinable()) {
        err_thread.join();
        if (cb.err_eof) cb.err_eof();
    }
    if (!inherit_stdio) {
        ::close(out_p[0]); ::close(err_p[0]);
    }
    if (status < 0) {
        log_error("waitpid failed");
        return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

#endif  // STDX_OS_WINDOWS

}   // namespace

Result capture(const std::string& exe, const std::vector<std::string>& args, const std::string& start_dir,
               const EnvMap& env, const std::vector<std::string>& append_path, bool auto_utf8)
{
    Result result;
    std::string out_raw, err_raw;
    OutputCallbacks cb;
    cb.out_chunk = [&](const char* data, std::size_t size) { out_raw.append(data, size); };
    cb.err_chunk = [&](const char* data, std::size_t size) { err_raw.append(data, size); };

    result.exit_code = execute(exe, args, start_dir, env, append_path, false, cb);
    if (result.exit_code < 0) {
        return result;
    }
    // 整段转换而非按块转换，避免 UTF-8 多字节字符被 64 KiB 块边界截断
    auto convert = [auto_utf8](const std::string& s) {
        return auto_utf8 ? encoding::auto_to_utf8(s) : s;
    };
    result.output = convert(out_raw) + convert(err_raw);
    return result;
}

int run(const std::string& exe, const std::vector<std::string>& args, const std::string& start_dir,
        const EnvMap& env, const std::vector<std::string>& append_path)
{
    return execute(exe, args, start_dir, env, append_path, true, {});
}

int run_streaming(const std::string& exe, const std::vector<std::string>& args, const std::string& start_dir,
                  const EnvMap& env, const std::vector<std::string>& append_path)
{
    std::mutex write_mutex;
    LineEmitter out_emitter(stdout, write_mutex);
    LineEmitter err_emitter(stderr, write_mutex);

    OutputCallbacks cb;
    cb.out_chunk = [&](const char* data, std::size_t size) { out_emitter.feed(data, size); };
    cb.err_chunk = [&](const char* data, std::size_t size) { err_emitter.feed(data, size); };
    cb.out_eof = [&]() { out_emitter.finish(); };
    cb.err_eof = [&]() { err_emitter.finish(); };

    const int code = execute(exe, args, start_dir, env, append_path, false, cb);
    std::fflush(stdout);
    std::fflush(stderr);
    return code;
}

std::string get_error()
{
    return stdx::get_error();
}

void clear_error()
{
    stdx::clear_error();
}

}   // namespace stdx::process
