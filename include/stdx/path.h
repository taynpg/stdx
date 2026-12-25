// 路径工具（命名空间 stdx::path）。
//
// 约定：
// - 所有 std::string / std::string_view 路径参数与返回值均为 UTF-8；
// - 库内统一使用 '/' 作为路径分隔符；Windows 下输入同时兼容 '\\'，
//   to_native_path() 负责转换为平台原生分隔符（Windows 为 '\\'），编码仍保持 UTF-8；
// - 除 get_exe_path / get_home / current_dir 外，其余函数只做字符串处理，不访问文件系统；
//   normalize() 仅做词法规范化，不解析符号链接；
// - 失败返回空串（或 false），原因写入 stdx::get_error()，成功时清空。
#pragma once

#include <string>
#include <string_view>

namespace stdx::path {

/// 当前可执行文件完整路径（UTF-8，'/' 分隔）。失败返回空串。
std::string get_exe_path();

/// 当前用户主目录（UTF-8，'/' 分隔，不含末尾分隔符）。失败返回空串。
std::string get_home();

/// 当前工作目录（UTF-8，'/' 分隔，不含末尾分隔符）。失败返回空串。
std::string current_dir();

/// 是否绝对路径：POSIX 为 '/...'；Windows 为 '/...'、'\\...'、'X:/...' 或 UNC '//server/share'。
bool is_absolute(std::string_view path);

/// 取路径最后一段名称（文件或目录名）。忽略末尾分隔符；根路径返回空串。
std::string get_name(std::string_view path);

/// 取父目录。忽略末尾分隔符；相对单层路径返回空串，根目录返回其自身。
std::string get_parent_dir(std::string_view path);

/// 拼接两段路径：b 为绝对路径时直接返回 b；否则在 a 后补一个分隔符再接 b。
/// 结果保持 '/' 分隔，不做 normalize()。
std::string join(std::string_view a, std::string_view b);

/// 拼接三段路径，等价于 join(join(a, b), c)。
std::string join(std::string_view a, std::string_view b, std::string_view c);

/// 词法规范化：折叠重复分隔符、去除 '.'、按 '..' 回退、去掉多余末尾分隔符。
/// 绝对路径的 '..' 不会越过根目录；相对路径保留无法回退的前导 '..'。
/// Windows 下保留盘符与 UNC 前缀；POSIX 下不把 '\\' 当作分隔符。
std::string normalize(std::string_view path);

/// 转换为原生分隔符（UTF-8 编码不变）：Windows 把 '/' 换成 '\\'，其他平台原样返回。
/// 如需本地 ANSI 字节串，可再调用 stdx::encoding::to_ansi()。
std::string to_native_path(std::string_view path);

/// 最近一次 stdx 操作失败的描述（等价于 stdx::get_error()，线程独立）。
std::string get_error();

/// 清空当前线程的错误状态（等价于 stdx::clear_error()）。
void clear_error();

}   // namespace stdx::path
