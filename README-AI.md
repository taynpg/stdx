# README-AI.md — stdx AI 使用指南

> 面向 AI 助手 / 自动化工具的导航文档。**本文件刻意保持精简，不复制 API 细节**——
> API 语义、参数约定、失败行为全部写在 `include/stdx/*.h` 的注释里，请直接读头文件。
> 这样源码演进时无需同步维护本文档，头文件即唯一事实来源。

## 项目速览

- C++17 静态库（CMake target: `stdx`），Windows / Linux / macOS
- 统一命名空间 `stdx::*`，函数 snake_case
- 字符串约定：除特别注明外，所有 `std::string` / `std::string_view` 均为 UTF-8
- 依赖：**零第三方依赖**（仅 C++17 标准库 + 平台系统 API）；POSIX 链接 `pthread`

## 目录结构

```
include/stdx/  # 公开头文件（含详细注释 = 完整 API 文档，AI 请直接读这里）
  platform.h   # 平台宏 STDX_OS_WINDOWS / STDX_OS_MACOS / STDX_OS_POSIX（header-only）
  version.h    # 版本信息 stdx::version() 与 STDX_VERSION_* 宏（header-only，当前 0.1.0）
  error.h      # 统一错误状态 get_error / clear_error（thread_local）
  console.h    # 终端 UTF-8 输出适配：接管标准流、ANSI 转义
  encoding.h   # UTF-8 / 本地 ANSI 互转、is_utf8 探测
  buffer.h     # 线程安全字节缓冲区：append / find / take（切帧）
  process.h    # 子进程执行：capture / run / run_streaming
  string.h     # 常用字符串操作（stdx::str）：split / join / trim / 大小写 / UTF-8 码点操作
  path.h       # 路径工具（stdx::path）：UTF-8 + '/' 统一表示，get_exe_path / get_home / join / normalize / to_native_path
  thread_pool.h # 固定大小线程池（stdx::ThreadPool）：enqueue / shutdown
  timer.h      # 单任务定时器（stdx::Timer）：start_once / start_interval / stop
  iner.h       # 二进制资源嵌入运行时（stdx::iner），配合 cmake/stdx_iner.cmake
cmake/
  stdx_iner.cmake  # 资源嵌入代码生成器：stdx_embed_resources / stdx_embed_resource_directory
src/           # 实现文件（AI 无需阅读，除非排查 bug）
tests/         # 用法示例与单元测试，可作为调用参考
```

## 集成方式

```cmake
add_subdirectory(stdx)
target_link_libraries(your_target PRIVATE stdx)
# 之后 #include <stdx/process.h> 即可
```

## 注意事项（仅列头文件之外的坑）

1. `encoding::to_ansi/to_utf8` 失败返回空串，与「输入为空」无法区分，需用 `get_error()` 区分。
2. `process::capture` 的 `output` 是 stdout+stderr 顺序拼接，不保证真实交错时序。
3. 失败原因统一经 `stdx::get_error()`（或各模块 `get_error()`）获取，库不向 stdout/stderr 打日志污染输出。
4. `stdx::iner` 的资源注册表按可执行模块隔离；资源必须与 `stdx::iner::read` 位于同一 exe/共享库。
5. `stdx::ThreadPool::shutdown()` 与 `stdx::Timer::stop()` 会 join 工作线程，不要在对应的回调内调用；`Timer` 回调异常保存在 `Timer::get_error()`，不是 thread_local 的 `stdx::get_error()`。
