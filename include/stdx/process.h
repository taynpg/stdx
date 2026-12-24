// 子进程执行（命名空间 stdx::process）。
//
// 仅依赖 C++17 标准库与平台系统 API（Windows CreateProcessW / POSIX fork+execvp），
// 统一处理：可执行文件查找、环境变量追加、PATH 追加、输出编码转换。
//
// 三个执行函数的公共参数约定：
// - exe:         可执行文件名或路径（UTF-8）
// - args:        参数列表（不含 argv[0]，UTF-8）
// - start_dir:   工作目录，默认 "."（当前目录，UTF-8）
// - env:         追加（不是替换）到子进程环境的环境变量（UTF-8）
// - append_path: 追加到子进程 PATH 末尾的目录（UTF-8）
//
// 失败语义：子进程无法启动时，capture 的 Result::exit_code 为 -1，
// run / run_streaming 返回 -1；原因可用 get_error() 获取（UTF-8，thread_local）。
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace stdx::process {

using EnvMap = std::unordered_map<std::string, std::string>;

/// capture() 的结果。exit_code 为 -1 表示子进程没能启动（原因见 get_error()）。
struct Result {
    int exit_code = -1;
    std::string output;   // stdout 与 stderr 顺序拼接；
                          // 不保证交错顺序与真实时序一致。
};

/// 运行并捕获输出。适合需要拿到结果文本的命令（git status 等）。
/// auto_utf8 为 true 时把子进程输出自动转成 UTF-8（内部用 encoding::auto_to_utf8）。
Result capture(const std::string& exe, const std::vector<std::string>& args, const std::string& start_dir = ".",
               const EnvMap& env = {}, const std::vector<std::string>& append_path = {}, bool auto_utf8 = true);

/// 直通运行：子进程的 stdout/stderr 直接接到当前进程，无缓冲。返回退出码。
int run(const std::string& exe, const std::vector<std::string>& args, const std::string& start_dir = ".",
        const EnvMap& env = {}, const std::vector<std::string>& append_path = {});

/// 流式运行：按行实时读取子进程输出，转 UTF-8 后写回当前进程的 stdout/stderr。
/// 适合 cmake、编译器这类长输出命令，可看到实时进度。返回退出码。
int run_streaming(const std::string& exe, const std::vector<std::string>& args, const std::string& start_dir = ".",
                  const EnvMap& env = {}, const std::vector<std::string>& append_path = {});

/// 最近一次 stdx 操作失败的描述（等价于 stdx::get_error()，线程独立）。
std::string get_error();

/// 清空当前线程的错误状态（等价于 stdx::clear_error()）。
void clear_error();

}   // namespace stdx::process
