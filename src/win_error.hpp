// 内部工具：Windows 系统错误码 -> UTF-8 文本（仅 Windows 编译）。
#pragma once

#include "stdx/platform.h"

#ifdef STDX_OS_WINDOWS
#  ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#  define NOMINMAX
#  endif
#  include <windows.h>
#  include <string>

namespace stdx::detail {

inline std::string win_error_message(DWORD err)
{
    wchar_t* raw = nullptr;
    const DWORD len = ::FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, 0, reinterpret_cast<LPWSTR>(&raw), 0, nullptr);
    std::string msg;
    if (raw && len > 0) {
        const int n = ::WideCharToMultiByte(CP_UTF8, 0, raw, static_cast<int>(len),
                                            nullptr, 0, nullptr, nullptr);
        if (n > 0) {
            msg.resize(static_cast<std::size_t>(n));
            ::WideCharToMultiByte(CP_UTF8, 0, raw, static_cast<int>(len),
                                  msg.data(), n, nullptr, nullptr);
        }
        ::LocalFree(raw);
    }
    if (msg.empty()) {
        msg = "Windows error " + std::to_string(err);
    }
    while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n' || msg.back() == ' ')) {
        msg.pop_back();
    }
    return msg;
}

}   // namespace stdx::detail
#endif   // STDX_OS_WINDOWS
