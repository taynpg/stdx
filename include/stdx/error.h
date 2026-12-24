// 统一错误状态（thread_local，无三方依赖）。
//
// 所有 stdx 模块在失败时写入 UTF-8 错误描述，成功时清空；
// 可通过 stdx::get_error() 或各模块的 get_error() 读取。
#pragma once

#include <string>

namespace stdx {

/// 最近一次 stdx 操作失败的 UTF-8 描述（线程独立）。
/// 空串表示无错误；成功的操作会清空上一次的错误。
std::string get_error();

/// 清空当前线程的错误状态。
void clear_error();

namespace detail {

/// 供各模块内部写入错误描述（UTF-8）。
void set_error(std::string message);

}   // namespace detail

}   // namespace stdx
