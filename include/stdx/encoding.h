// 编码转换（命名空间 stdx::encoding）。
//
// UTF-8 与本地 ANSI 互转。本地 ANSI 在 Windows 上即系统代码页
// （中文系统为 GBK/CP936）；非 Windows 平台本地编码就是 UTF-8，
// 所有转换函数原样返回输入。
//
// 约定：
// - to_ansi 的返回值、to_utf8 的入参为本地 ANSI 编码字节串；
// - 其余参数与返回值均为 UTF-8；
// - to_ansi / to_utf8 失败返回空串，原因用 get_error() 获取。
#pragma once

#include <string>
#include <string_view>

namespace stdx::encoding {

/// 判断字节串是否为合法 UTF-8。
/// 自实现校验（无三方依赖）：长度、续字节、超长编码、UTF-16 代理区、超过 U+10FFFF。
bool is_utf8(std::string_view text);

/// UTF-8 -> ANSI。转换失败返回空串，原因可用 get_error() 获取。
std::string to_ansi(std::string_view utf8);

/// ANSI -> UTF-8。转换失败返回空串，原因可用 get_error() 获取。
std::string to_utf8(std::string_view ansi);

/// 自动识别：已是合法 UTF-8 就原样返回，否则按 ANSI 转 UTF-8。
/// 适合处理子进程输出等「编码不确定」的文本。
std::string auto_to_utf8(std::string_view text);

/// 最近一次 stdx 操作失败的描述（等价于 stdx::get_error()，线程独立）。
/// 注意：转换失败返回空串与「输入本来就是空串」无法区分，
/// 需要区分时先检查 get_error() 是否非空。
std::string get_error();

/// 清空当前线程的错误状态（等价于 stdx::clear_error()）。
void clear_error();

}   // namespace stdx::encoding
