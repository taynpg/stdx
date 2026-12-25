// 版本信息（header-only，无依赖）。
//
// 修改版本时只需更新 STDX_VERSION_MAJOR / STDX_VERSION_MINOR / STDX_VERSION_PATCH，
// STDX_VERSION 字符串与 STDX_VERSION_ID 数值会自动从三项生成；
// 同时请同步 CMakeLists.txt 中 project(stdx VERSION ...)。
#pragma once

#include <cstdint>

#define STDX_VERSION_MAJOR 0
#define STDX_VERSION_MINOR 1
#define STDX_VERSION_PATCH 0

#define STDX_VERSION_STRINGIFY_IMPL(a, b, c) #a "." #b "." #c
#define STDX_VERSION_STRINGIFY(a, b, c) STDX_VERSION_STRINGIFY_IMPL(a, b, c)

/// "major.minor.patch" 字符串字面量，例如 "0.1.0"。
#define STDX_VERSION STDX_VERSION_STRINGIFY(STDX_VERSION_MAJOR, STDX_VERSION_MINOR, STDX_VERSION_PATCH)

/// 数值版本：高 16 位 major，中间 8 位 minor，低 8 位 patch（0.1.0 -> 0x000100）。
#define STDX_VERSION_ID                                                       \
    ((static_cast<std::uint32_t>(STDX_VERSION_MAJOR) << 16) |                 \
     (static_cast<std::uint32_t>(STDX_VERSION_MINOR) << 8) |                  \
     static_cast<std::uint32_t>(STDX_VERSION_PATCH))

namespace stdx {

/// 版本字符串 "major.minor.patch"（静态字符串字面量，可隐式转 std::string_view）。
constexpr const char* version() noexcept
{
    return STDX_VERSION;
}

/// 主版本号。
constexpr int version_major() noexcept
{
    return STDX_VERSION_MAJOR;
}

/// 次版本号。
constexpr int version_minor() noexcept
{
    return STDX_VERSION_MINOR;
}

/// 修订号。
constexpr int version_patch() noexcept
{
    return STDX_VERSION_PATCH;
}

/// 数值版本，等价于 STDX_VERSION_ID，便于编译期比较。
constexpr std::uint32_t version_id() noexcept
{
    return STDX_VERSION_ID;
}

}   // namespace stdx
