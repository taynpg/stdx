# stdx

常用 C++17 功能库。模块化、UTF-8 优先、**零第三方依赖**（仅标准库 + 系统 API），Windows / Linux / macOS 可用。

## 模块

| 头文件 | 内容 |
|---|---|
| `stdx/console.h` | 终端输出：Windows 控制台 UTF-8 适配（接管 `std::cout/cerr/clog`）、ANSI 转义支持、UTF-8 locale |
| `stdx/encoding.h` | UTF-8 / 本地 ANSI（Windows 即 GBK 等代码页）互转、`is_utf8` 探测 |
| `stdx/buffer.h` | 线程安全字节缓冲区：收数据（`append`）、找帧（`find`）、取帧（`take`） |
| `stdx/process.h` | 子进程执行：捕获输出 / 直通 / 按行流式转发（系统 API 实现） |
| `stdx/error.h` | 统一错误状态：`get_error()` / `clear_error()`（UTF-8，thread_local） |
| `stdx/string.h` | 常用字符串操作：split / join / trim / 大小写 / 替换 / UTF-8 码点切片 |
| `stdx/path.h` | 路径工具：`get_exe_path` / `get_home` / `get_name` / `get_parent_dir` / `join` / `normalize` / `to_native_path` |
| `stdx/thread_pool.h` | 固定大小线程池：`enqueue` / `shutdown` |
| `stdx/timer.h` | 单任务定时器：`start_once` / `start_interval` / `stop` |
| `stdx/iner.h` | 二进制资源嵌入运行时（配合 `cmake/stdx_iner.cmake`，把图片/配置等编译进程序） |
| `stdx/platform.h` | 平台宏（`STDX_OS_WINDOWS` / `STDX_OS_MACOS` / `STDX_OS_POSIX`） |
| `stdx/version.h` | 版本信息：`stdx::version()` / `STDX_VERSION`（当前 `0.1.0`） |

统一命名空间 `stdx::*`，函数 snake_case。

## 用法

### 版本信息

```cpp
#include <stdx/version.h>

stdx::version();          // "0.1.0"（const char*，可隐式转 std::string_view）
stdx::version_major();    // 0
stdx::version_minor();    // 1
stdx::version_patch();    // 0
stdx::version_id();       // 0x000100
// 编译期宏：STDX_VERSION / STDX_VERSION_MAJOR / STDX_VERSION_MINOR / STDX_VERSION_PATCH / STDX_VERSION_ID
```

### 终端 UTF-8 输出

Windows 控制台按本地代码页解释字节，直接写 UTF-8 会乱码。`init()` 把标准流
换成 UTF-8 适配的 streambuf：连着控制台时转宽字符写 `WriteConsoleW`；被重定向
到文件/管道时原样转发，一个字节不改。

```cpp
#include <stdx/console.h>

int main() {
    stdx::console::init();              // 幂等；非 Windows 平台为空操作
    stdx::console::write("你好，世界\n");
    stdx::console::write_error("错误信息走 stderr\n");
}
```

`printf` 系不受接管，配合 `stdx::console::use_utf8_locale()` 使用（Win10 1803+）。

### 编码转换

```cpp
#include <stdx/encoding.h>

stdx::encoding::is_utf8(text);        // 合法性探测（校验超长/代理区/越界）
stdx::encoding::to_ansi(utf8);        // UTF-8 -> ANSI，失败返回空串
stdx::encoding::to_utf8(ansi);        // ANSI -> UTF-8
stdx::encoding::auto_to_utf8(text);   // 已是合法 UTF-8 则原样，否则按 ANSI 转
```

非 Windows 平台本地编码即 UTF-8，转换原样返回。

### 子进程

```cpp
#include <stdx/process.h>

// 捕获输出（stdout + stderr 顺序拼接），自动转 UTF-8
stdx::process::Result r = stdx::process::capture("git", {"status"});
if (r.exit_code == 0) { /* r.output */ }

// 直通：子进程输出直接走当前控制台
stdx::process::run("cmake", {"--version"});

// 按行实时转发到当前 stdout/stderr（适合编译器等长输出命令）
stdx::process::run_streaming("cmake", {"--build", "build"});

// 可选参数：工作目录、追加环境变量、追加 PATH
stdx::process::capture("cmd", {"/c", "echo hi"}, ".",
                       {{"MY_VAR", "1"}}, {"C:/tools"});
```

失败（无法启动等）时 `exit_code` 为 -1，原因可用 `stdx::get_error()`（或各模块的 `get_error()`）读取，UTF-8、thread_local，成功时自动清空。

### 线程安全缓冲区

```cpp
#include <stdx/buffer.h>

stdx::Buffer buf;
buf.append(data, size);                  // 接收网络/管道数据
std::size_t pos = buf.find("\r\n\r\n");  // 找帧边界，未找到为 std::string::npos
std::string frame = buf.take(pos);       // 取出并移除
```

### 字符串操作

统一在 `stdx::str` 命名空间，输入/输出为 UTF-8，大小写与空白处理仅作用于 ASCII 字节（不破坏 UTF-8 中文）；按码点处理用 `utf8_*` 系列。

```cpp
#include <stdx/string.h>

stdx::str::to_upper("Hello 世界");          // "HELLO 世界"
stdx::str::trim("  a,b  ");                 // "a,b"
stdx::str::split("a,b,,c", ',', false);     // {"a", "b", "c"}
stdx::str::join(std::vector<std::string>{"a", "b"}, "::");  // "a::b"
stdx::str::replace("a-b-c", "-", "+");      // "a+b+c"
stdx::str::utf8_substr("a你😀b", 1, 2);     // "你😀"（按码点，不切碎 UTF-8）
stdx::str::utf8_reverse("a你😀b");          // "b😀你a"
```

参数非法（如空分隔符）时写入 `stdx::get_error()`，成功时自动清空。

### 路径工具

路径统一为 UTF-8、以 `/` 分隔；Windows 输入兼容 `\`，`to_native_path()` 输出原生分隔符（仍为 UTF-8）。
`normalize()` 只做词法规范化，不访问文件系统、不解析符号链接。

```cpp
#include <stdx/path.h>

stdx::path::get_exe_path();                        // 当前可执行文件绝对路径
stdx::path::get_home();                            // 用户主目录（无末尾分隔符）
stdx::path::current_dir();                         // 当前工作目录

stdx::path::get_name("C:/a/b.txt");                // "b.txt"
stdx::path::get_parent_dir("C:/a/b.txt");          // "C:/a"
stdx::path::join("a", "b", "c.txt");               // "a/b/c.txt"
stdx::path::normalize("a/b/.././c//d/");           // "a/c/d"
stdx::path::to_native_path("a/b/c.txt");           // Windows: "a\\b\\c.txt"
```

`join()` 遇到绝对路径的第二段会直接返回该绝对路径；失败（如无法获取主目录）返回空串并写入 `stdx::get_error()`。

### 线程池与定时器

```cpp
#include <stdx/thread_pool.h>
#include <stdx/timer.h>

stdx::ThreadPool pool(4);
auto result = pool.enqueue([](int a, int b) { return a + b; }, 1, 2);
int sum = result.get();          // 任务异常保存在 future 中
pool.shutdown();                 // 析构时也会自动调用，等待已入队任务完成

stdx::Timer timer([] { /* 定时回调 */ });
timer.start_once(std::chrono::milliseconds(100));     // 100ms 后执行一次
timer.start_interval(std::chrono::milliseconds(500)); // 每 500ms 重复执行
timer.stop();
```

`shutdown()` 后继续 `enqueue()` 会得到携带异常的就绪 future，并写入 `stdx::get_error()`。
定时器的 `start_once` / `start_interval` / `stop` 失败时返回 `false`（或空回调）并写入
`stdx::get_error()`；回调自身抛出的异常不会终止进程，可用 `timer.get_error()` 读取。
回调内不要调用同一 `Timer` 的 `start_*` / `stop()`，也不要在线程池任务内调用 `shutdown()`。

### 嵌入二进制资源（`stdx::iner`）

构建期用纯 CMake 生成器把任意文件编成 C++ 字节数组，运行时按虚拟路径读取（或直接用生成的符号，零查找开销）。

```cmake
# 使用前显式包含生成器（也可在 add_subdirectory(stdx) 前设置 STDX_ENABLE_INER=ON）
include("${CMAKE_CURRENT_SOURCE_DIR}/stdx/cmake/stdx_iner.cmake")

add_executable(my_app src/main.cpp)
# 方式 A：递归嵌入整个目录（保留相对目录结构）
stdx_embed_resource_directory(my_app "${CMAKE_CURRENT_SOURCE_DIR}/assets")
# 方式 B：显式列举（BASE_DIR 默认 CMAKE_CURRENT_SOURCE_DIR）
# stdx_embed_resources(my_app RESOURCES assets/images/logo.png assets/config/app.json)
```

```cpp
#include <stdx/iner.h>
#include <stdx_iner_resources.h>   // 构建期自动生成，默认文件名

if (auto r = stdx::iner::read("images/logo.png")) {
    // r->data / r->size / r->bytes() / r->as_string_view()
}
// 直接符号：stdx::iner::embedded::images_logo_png、images_logo_png_size
// 其他接口：stdx::iner::exists(path)、stdx::iner::list()
```

- 路径查找：`/` 与 `\` 等价，精确匹配失败时回退到大小写不敏感匹配
- `PREFIX <prefix>` 给虚拟路径加前缀；`OUTPUT_NAME <name>` 区分多组资源（默认 `stdx_iner_resources`）
- 注册表按**可执行模块隔离**：资源嵌入哪个 exe / 共享库，就在同一模块内查找
- 空资源占 1 字节占位，但 `size` 仍为 0；生成文件位于构建目录 `stdx_iner_generated/`，勿手改

## 构建

`STDX_DEVELOP_CONFIG`、`STDX_BUILD_TESTS` 与 `STDX_ENABLE_INER` 默认均为 `OFF`（源码嵌入宿主工程时不额外加载开发配置、测试目标与资源嵌入 CMake 函数）；本地开发验证时显式打开测试：

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTDX_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

需要 C++17 编译器与 CMake 3.16+；POSIX 下自动链接 `Threads::Threads`，Windows 下 clang/GCC 额外链接 `-static-libstdc++`。无需任何第三方库。
