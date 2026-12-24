#include "stdx/encoding.h"

#include "stdx/error.h"
#include "stdx/platform.h"

#include <limits>

#ifdef STDX_OS_WINDOWS
#  ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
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
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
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
    if (wide.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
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

std::string auto_to_utf8(std::string_view text)
{
    if (is_utf8(text)) {
        return std::string(text);
    }
    return to_utf8(text);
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
