// 平台探测宏（header-only，无依赖）。
#pragma once

// 三个宏恰好有一个被定义为 1，其余未定义。新代码请使用 STDX_OS_* 判断平台，
// 不要直接使用 _WIN32 等平台原生宏。
#if defined(_WIN32) || defined(_WIN64)
#define STDX_OS_WINDOWS 1
#elif defined(__APPLE__)
#define STDX_OS_MACOS 1
#else
#define STDX_OS_POSIX 1
#endif
