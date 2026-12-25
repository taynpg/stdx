#include "stdx/encoding.h"

#include "stdx/error.h"
#include "stdx/platform.h"

#include <limits>

#ifdef STDX_OS_WINDOWS
#  ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#  define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace stdx::encoding {

bool is_utf8(std::string_view text)
{
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    const auto* end = p + text.size();

    while (p < end) {
        const unsigned char lead = *p;

        if (lead < 0x80) {   // ASCII
            ++p;
            continue;
        }

        std::size_t follow;           // 续字节数
        unsigned int codepoint;
        unsigned int min_codepoint;   // 拒绝超长编码的下限
        if ((lead & 0xE0) == 0xC0) {
            follow = 1;
            codepoint = lead & 0x1Fu;
            min_codepoint = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            follow = 2;
            codepoint = lead & 0x0Fu;
            min_codepoint = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            follow = 3;
            codepoint = lead & 0x07u;
            min_codepoint = 0x10000;
        } else {
            return false;   // 续字节当头字节，或 5/6 字节形式
        }

        if (static_cast<std::size_t>(end - p) < follow + 1) {
            return false;   // 序列被截断
        }
        for (std::size_t i = 1; i <= follow; ++i) {
            if ((p[i] & 0xC0) != 0x80) {
                return false;   // 续字节格式不对
            }
            codepoint = (codepoint << 6) | (p[i] & 0x3Fu);
        }

        if (codepoint < min_codepoint) {                    // 超长编码
            return false;
        }
        if (codepoint > 0x10FFFF) {                         // 超出 Unicode 范围
            return false;
        }
        if (codepoint >= 0xD800 && codepoint <= 0xDFFF) {   // UTF-16 代理区
            return false;
        }
        p += follow + 1;
    }
    return true;
}

#ifdef STDX_OS_WINDOWS

namespace {

/// 多字节(codepage) -> UTF-16。失败写入 stdx::detail::set_error 并返回空串。
std::wstring to_wide(UINT codepage, std::string_view text, DWORD flags)
{
    if (text.empty()) {
        return {};
    }
    if (text.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        detail::set_error("输入过长，无法转换为 UTF-16");
        return {};
    }
    const int size = static_cast<int>(text.size());
    const int length = MultiByteToWideChar(codepage, flags, text.data(), size, nullptr, 0);
    if (length <= 0) {
        detail::set_error("MultiByteToWideChar 失败（" + std::to_string(::GetLastError()) + "）：无效的多字节序列");
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(codepage, flags, text.data(), size, wide.data(), length) != length) {
        detail::set_error("MultiByteToWideChar 失败（" + std::to_string(::GetLastError()) + "）");
        return {};
    }
    return wide;
}

/// UTF-16 -> 多字节(codepage)。失败写入 stdx::detail::set_error 并返回空串。
std::string from_wide(UINT codepage, const std::wstring& wide, DWORD flags)
{
    if (wide.empty()) {
        return {};
    }
    if (wide.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        detail::set_error("输入过长，无法转换为多字节编码");
        return {};
    }
    const int size = static_cast<int>(wide.size());
    const int length = WideCharToMultiByte(codepage, flags, wide.data(), size, nullptr, 0, nullptr, nullptr);
    if (length <= 0) {
        detail::set_error("WideCharToMultiByte 失败（" + std::to_string(::GetLastError()) + "）：无法映射到目标代码页");
        return {};
    }
    std::string out(static_cast<std::size_t>(length), '\0');
    if (WideCharToMultiByte(codepage, flags, wide.data(), size, out.data(), length, nullptr, nullptr) != length) {
        detail::set_error("WideCharToMultiByte 失败（" + std::to_string(::GetLastError()) + "）");
        return {};
    }
    return out;
}

}   // namespace

std::string to_ansi(std::string_view utf8)
{
    clear_error();
    // WC_NO_BEST_FIT_CHARS：无法映射的字符用默认占位符，而不是"最接近"的近似字
    return from_wide(CP_ACP, to_wide(CP_UTF8, utf8, MB_ERR_INVALID_CHARS), WC_NO_BEST_FIT_CHARS);
}

std::string to_utf8(std::string_view ansi)
{
    clear_error();
    return from_wide(CP_UTF8, to_wide(CP_ACP, ansi, 0), 0);
}

#else   // !STDX_OS_WINDOWS

std::string to_ansi(std::string_view utf8)
{
    clear_error();
    return std::string(utf8);
}

std::string to_utf8(std::string_view ansi)
{
    clear_error();
    return std::string(ansi);
}

#endif  // STDX_OS_WINDOWS

#ifdef STDX_OS_WINDOWS
namespace {

/// 从 pos 处解析一个 UTF-8 码点，返回序列长度；非法返回 0，同时输出码点。
std::size_t utf8_seq(std::string_view text, std::size_t pos, unsigned int* cp = nullptr)
{
    const auto* p = reinterpret_cast<const unsigned char*>(text.data());
    const std::size_t n = text.size();
    if (pos >= n) {
        return 0;
    }
    const unsigned char lead = p[pos];
    std::size_t follow = 0;
    unsigned int codepoint = 0;
    unsigned int min_codepoint = 0;
    if (lead < 0x80) {
        if (cp) *cp = lead;
        return 1;
    }
    if ((lead & 0xE0) == 0xC0) {
        follow = 1;
        codepoint = lead & 0x1Fu;
        min_codepoint = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
        follow = 2;
        codepoint = lead & 0x0Fu;
        min_codepoint = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
        follow = 3;
        codepoint = lead & 0x07u;
        min_codepoint = 0x10000;
    } else {
        return 0;
    }
    if (n - pos < follow + 1) {
        return 0;
    }
    for (std::size_t i = 1; i <= follow; ++i) {
        if ((p[pos + i] & 0xC0) != 0x80) {
            return 0;
        }
        codepoint = (codepoint << 6) | (p[pos + i] & 0x3Fu);
    }
    if (codepoint < min_codepoint || codepoint > 0x10FFFF ||
        (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
        return 0;
    }
    if (cp) *cp = codepoint;
    return follow + 1;
}

bool is_cjk_codepoint(unsigned int cp)
{
    return (cp >= 0x4E00 && cp <= 0x9FFF) ||   // CJK 统一表意文字
           (cp >= 0x3000 && cp <= 0x303F) ||   // CJK 标点
           (cp >= 0xFF00 && cp <= 0xFFEF);     // 全角形式
}

}   // namespace
#endif

std::string auto_to_utf8(std::string_view text)
{
    if (is_utf8(text)) {
        return std::string(text);
    }
#ifdef STDX_OS_WINDOWS
    // 整行不是合法 UTF-8 时，不能直接把整行当 ANSI 转码：
    // 若行内混有合法的 UTF-8 中文片段（例如子进程偶发夹带一个非法字节），
    // 整行按 GBK 重解会把已有的 UTF-8 中文二次编码成 "锛屾垨..." 乱码。
    // 仅当检测到行内确有合法 UTF-8 汉字时，按片段混合转换；纯 GBK 行仍整体转码。
    bool has_utf8_cjk = false;
    for (std::size_t i = 0; i < text.size();) {
        unsigned int cp = 0;
        const std::size_t len = utf8_seq(text, i, &cp);
        if (len == 0) {
            ++i;
            continue;
        }
        if (len > 1 && is_cjk_codepoint(cp)) {
            has_utf8_cjk = true;
            break;
        }
        i += len;
    }
    if (!has_utf8_cjk) {
        return to_utf8(text);
    }
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        std::size_t j = i;
        for (;;) {
            const std::size_t len = utf8_seq(text, j);
            if (len == 0) {
                break;
            }
            j += len;
        }
        if (j > i) {
            out.append(text.substr(i, j - i));
            i = j;
        } else {
            std::size_t k = i;
            while (k < text.size() && utf8_seq(text, k) == 0) {
                ++k;
            }
            out += to_utf8(text.substr(i, k - i));
            i = k;
        }
    }
    return out;
#else
    return std::string(text);
#endif
}

std::string get_error()
{
    return stdx::get_error();
}

void clear_error()
{
    stdx::clear_error();
}

}   // namespace stdx::encoding
