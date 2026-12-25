#include "stdx/path.h"

#include "stdx/encoding.h"
#include "stdx/error.h"
#include "stdx/platform.h"
#include "win_error.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#if defined(STDX_OS_WINDOWS)
#  ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#  define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include "pwd.h"
#  include "unistd.h"
#  if defined(STDX_OS_MACOS)
#    include <mach-o/dyld.h>
#  endif
#endif

namespace stdx::path {

namespace {

#if defined(STDX_OS_WINDOWS)
constexpr bool kIsWindows = true;
#else
constexpr bool kIsWindows = false;
#endif

bool is_sep(char c)
{
    return c == '/' || (kIsWindows && c == '\\');
}

std::string to_slash(std::string_view p)
{
    std::string out(p);
    if (kIsWindows) {
        std::replace(out.begin(), out.end(), '\\', '/');
    }
    return out;
}

bool ends_with_sep(std::string_view s)
{
    return !s.empty() && is_sep(s.back());
}

bool is_drive_letter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool has_drive(std::string_view s)
{
    return s.size() >= 2 && is_drive_letter(s[0]) && s[1] == ':';
}

bool is_drive_root(std::string_view s)
{
    if (!has_drive(s) || s.size() < 3) {
        return false;
    }
    for (std::size_t i = 2; i < s.size(); ++i) {
        if (!is_sep(s[i])) {
            return false;
        }
    }
    return true;
}

bool is_unc_prefix(std::string_view s)
{
    return s.size() >= 2 && s[0] == '/' && s[1] == '/';
}

std::string rstrip_sep(std::string_view sv)
{
    std::string s = to_slash(sv);
    if (s.empty()) {
        return s;
    }
    if (is_drive_root(s)) {
        return s.substr(0, 3);   // "C:/"
    }
    while (s.size() > 1 && is_sep(s.back())) {
        s.pop_back();
    }
    return s;
}

#if defined(STDX_OS_WINDOWS)

std::string wide_to_utf8(const std::wstring& wide)
{
    if (wide.empty()) {
        return {};
    }
    if (wide.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        detail::set_error("Windows 路径过长，无法转换为 UTF-8");
        return {};
    }
    const int size = static_cast<int>(wide.size());
    const int length = ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), size, nullptr, 0, nullptr, nullptr);
    if (length <= 0) {
        detail::set_error(detail::win_error_message(::GetLastError()));
        return {};
    }
    std::string out(static_cast<std::size_t>(length), '\0');
    if (::WideCharToMultiByte(CP_UTF8, 0, wide.data(), size, out.data(), length, nullptr, nullptr) != length) {
        detail::set_error(detail::win_error_message(::GetLastError()));
        return {};
    }
    return out;
}

std::string get_env_wide(const wchar_t* name)
{
    const DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) {
        return {};
    }
    std::wstring buf(size, L'\0');
    const DWORD got = ::GetEnvironmentVariableW(name, buf.data(), size);
    if (got == 0 || got >= size) {
        return {};
    }
    buf.resize(got);
    return wide_to_utf8(buf);
}

template <class Fn>
std::string query_windows_path(Fn fn)
{
    std::vector<wchar_t> buf(MAX_PATH);
    for (int attempt = 0; attempt < 8; ++attempt) {
        const DWORD n = fn(buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) {
            detail::set_error(detail::win_error_message(::GetLastError()));
            return {};
        }
        if (n < buf.size()) {
            buf.resize(n);
            return to_slash(wide_to_utf8(std::wstring(buf.begin(), buf.end())));
        }
        buf.resize(buf.size() * 2);
    }
    detail::set_error("Windows 路径过长");
    return {};
}

#else

std::string read_link(const char* path)
{
    std::vector<char> buf(4096);
    for (int attempt = 0; attempt < 8; ++attempt) {
        const ssize_t n = ::readlink(path, buf.data(), buf.size());
        if (n < 0) {
            detail::set_error(std::strerror(errno));
            return {};
        }
        if (static_cast<std::size_t>(n) < buf.size()) {
            return encoding::auto_to_utf8(std::string(buf.data(), static_cast<std::size_t>(n)));
        }
        buf.resize(buf.size() * 2);
    }
    detail::set_error("符号链接路径过长");
    return {};
}

#endif

}   // namespace

std::string get_exe_path()
{
    clear_error();
#if defined(STDX_OS_WINDOWS)
    return query_windows_path([](LPWSTR data, DWORD size) {
        return ::GetModuleFileNameW(nullptr, data, size);
    });
#elif defined(STDX_OS_MACOS)
    std::uint32_t size = 0;
    if (_NSGetExecutablePath(nullptr, &size) != 0) {
        detail::set_error("_NSGetExecutablePath 获取缓冲区大小失败");
        return {};
    }
    std::vector<char> buf(size + 1, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) {
        detail::set_error("_NSGetExecutablePath 获取可执行文件路径失败");
        return {};
    }
    if (char* resolved = ::realpath(buf.data(), nullptr)) {
        std::string out(resolved);
        std::free(resolved);
        return encoding::auto_to_utf8(out);
    }
    return encoding::auto_to_utf8(std::string(buf.data()));
#else
    return read_link("/proc/self/exe");
#endif
}

std::string get_home()
{
    clear_error();
#if defined(STDX_OS_WINDOWS)
    std::string home = get_env_wide(L"USERPROFILE");
    if (!home.empty()) {
        return rstrip_sep(home);
    }
    const std::string drive = get_env_wide(L"HOMEDRIVE");
    const std::string dir = get_env_wide(L"HOMEPATH");
    if (!drive.empty() && !dir.empty()) {
        return rstrip_sep(drive + dir);
    }
#else
    if (const char* env = std::getenv("HOME")) {
        if (*env != '\0') {
            return rstrip_sep(encoding::auto_to_utf8(env));
        }
    }
    if (struct passwd* pw = ::getpwuid(::getuid())) {
        if (pw->pw_dir && *pw->pw_dir != '\0') {
            return rstrip_sep(encoding::auto_to_utf8(pw->pw_dir));
        }
    }
#endif
    detail::set_error("无法获取用户主目录");
    return {};
}

std::string current_dir()
{
    clear_error();
#if defined(STDX_OS_WINDOWS)
    std::string dir = query_windows_path([](LPWSTR data, DWORD size) {
        return ::GetCurrentDirectoryW(size, data);
    });
    return dir.empty() ? dir : rstrip_sep(dir);
#else
    std::vector<char> buf(4096);
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (::getcwd(buf.data(), buf.size()) != nullptr) {
            return rstrip_sep(encoding::auto_to_utf8(std::string(buf.data())));
        }
        if (errno == ERANGE) {
            buf.resize(buf.size() * 2);
            continue;
        }
        detail::set_error(std::strerror(errno));
        return {};
    }
    detail::set_error("当前工作目录路径过长");
    return {};
#endif
}

bool is_absolute(std::string_view path)
{
    clear_error();
    const std::string s = to_slash(path);
    if (s.empty()) {
        return false;
    }
    if (s[0] == '/') {
        return true;
    }
    return kIsWindows && has_drive(s) && s.size() >= 3 && s[2] == '/';
}

std::string get_name(std::string_view path)
{
    clear_error();
    const std::string s = rstrip_sep(path);
    if (s.empty()) {
        return {};
    }
    const std::size_t pos = s.rfind('/');
    return pos == std::string::npos ? s : s.substr(pos + 1);
}

std::string get_parent_dir(std::string_view path)
{
    clear_error();
    const std::string s = rstrip_sep(path);
    if (s.empty() || s == "/" || (kIsWindows && is_drive_root(s))) {
        return s;
    }
    const std::size_t pos = s.rfind('/');
    if (pos == std::string::npos) {
        return {};
    }
    if (pos == 0) {
        return "/";
    }
    if (kIsWindows && has_drive(s) && pos == 2) {
        return s.substr(0, 3);   // "C:/"
    }
    return rstrip_sep(std::string_view(s).substr(0, pos));
}

std::string join(std::string_view a, std::string_view b)
{
    clear_error();
    const std::string left = to_slash(a);
    const std::string right = to_slash(b);
    if (is_absolute(right)) {
        return right;
    }
    if (left.empty()) {
        return right;
    }
    if (right.empty()) {
        return left;
    }
    if (ends_with_sep(left)) {
        return left + right;
    }
    return left + "/" + right;
}

std::string join(std::string_view a, std::string_view b, std::string_view c)
{
    clear_error();
    return join(join(a, b), c);
}

std::string normalize(std::string_view path)
{
    clear_error();
    const std::string s = to_slash(path);
    if (s.empty()) {
        return {};
    }

    std::string prefix;
    bool rooted = false;
    std::string_view rest(s);

    if (kIsWindows && is_unc_prefix(s)) {
        std::size_t pos = 2;
        while (pos < s.size() && s[pos] == '/') {
            ++pos;
        }
        const std::size_t server_end = s.find('/', pos);
        const std::string server = server_end == std::string::npos
                                       ? s.substr(pos)
                                       : s.substr(pos, server_end - pos);
        prefix = "//" + server;
        if (server_end != std::string::npos) {
            pos = server_end;
            while (pos < s.size() && s[pos] == '/') {
                ++pos;
            }
            const std::size_t share_end = s.find('/', pos);
            const std::string share = share_end == std::string::npos
                                          ? s.substr(pos)
                                          : s.substr(pos, share_end - pos);
            if (!share.empty()) {
                prefix += "/" + share;
            }
            if (share_end != std::string::npos) {
                rest = std::string_view(s).substr(share_end);
            }
        }
        rooted = true;
    } else if (kIsWindows && has_drive(s) && (s.size() == 2 || s[2] == '/')) {
        prefix = s.substr(0, 2);
        rooted = s.size() >= 3;
        rest = std::string_view(s).substr(rooted ? 3 : 2);
    } else if (s[0] == '/') {
        rooted = true;
        rest = std::string_view(s).substr(1);
    }

    std::vector<std::string> parts;
    for (std::size_t i = 0; i < rest.size();) {
        std::size_t j = rest.find('/', i);
        if (j == std::string_view::npos) {
            j = rest.size();
        }
        const std::string_view comp = rest.substr(i, j - i);
        i = j + 1;
        if (comp.empty() || comp == ".") {
            continue;
        }
        if (comp == "..") {
            if (!parts.empty() && parts.back() != "..") {
                parts.pop_back();
            } else if (!rooted) {
                parts.emplace_back("..");
            }
        } else {
            parts.emplace_back(comp);
        }
    }

    std::string joined;
    for (const auto& part : parts) {
        if (!joined.empty()) {
            joined.push_back('/');
        }
        joined += part;
    }

    if (prefix.empty()) {
        if (rooted) {
            return joined.empty() ? "/" : "/" + joined;
        }
        return joined.empty() ? "." : joined;
    }
    if (joined.empty()) {
        if (rooted && has_drive(prefix)) {
            return prefix + "/";
        }
        return prefix;
    }
    if (rooted || is_unc_prefix(prefix)) {
        return prefix + "/" + joined;
    }
    return prefix + joined;
}

std::string to_native_path(std::string_view path)
{
    clear_error();
    std::string out(path);
    if (kIsWindows) {
        std::replace(out.begin(), out.end(), '/', '\\');
    }
    return out;
}

std::string get_error()
{
    return stdx::get_error();
}

void clear_error()
{
    stdx::clear_error();
}

}   // namespace stdx::path
