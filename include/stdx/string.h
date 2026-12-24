// 常用字符串操作（命名空间 stdx::str）。
//
// 除特别注明外，所有输入/输出均为 UTF-8 字节串。大小写转换、空白修剪与
// ASCII 比较只处理 ASCII 字节（UTF-8 多字节序列的字节均 >= 0x80，原样保留），
// 需要按字符（码点）处理时用 utf8_* 系列函数。
//
// 所有函数成功时清空统一错误状态；参数非法（如空分隔符）时写入错误描述，
// 可用 stdx::str::get_error() 或 stdx::get_error() 获取。
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "stdx/error.h"

namespace stdx::str {

/// ASCII 大小写转换（非 ASCII 字节原样保留，不破坏 UTF-8 编码）。
std::string to_lower(std::string_view s);
std::string to_upper(std::string_view s);

/// ASCII 大小写不敏感比较（非 ASCII 字节按字节比较）。
bool iequals(std::string_view a, std::string_view b);

/// 去除两端 ASCII 空白（' ' \t \n \r \v \f）。
std::string trim(std::string_view s);
std::string trim_left(std::string_view s);
std::string trim_right(std::string_view s);

/// 按分隔符拆分；keep_empty=false 时跳过空字段。
/// delim 为空时写入错误并返回空 vector。
std::vector<std::string> split(std::string_view s, char delim, bool keep_empty = true);
std::vector<std::string> split(std::string_view s, std::string_view delim, bool keep_empty = true);

/// 只拆第一次。找到返回 true 并填入 left/right；未找到返回 false，
/// 此时 left 为原串、right 为空。delim 为空时写入错误并返回 false。
bool split_once(std::string_view s, char delim, std::string& left, std::string& right);
bool split_once(std::string_view s, std::string_view delim, std::string& left, std::string& right);

/// 用 delim 拼接任意 range of string-like 元素（如 vector<string>、
/// vector<string_view>、initializer_list<string_view>）。
template <typename Range>
std::string join(const Range& parts, std::string_view delim)
{
    std::size_t total = 0;
    std::size_t n = 0;
    for (const auto& part : parts) {
        total += std::string_view(part).size();
        ++n;
    }
    if (n > 1) {
        total += delim.size() * (n - 1);
    }

    std::string out;
    out.reserve(total);
    bool first = true;
    for (const auto& part : parts) {
        if (!first) {
            out.append(delim.data(), delim.size());
        }
        const std::string_view sv(part);
        out.append(sv.data(), sv.size());
        first = false;
    }
    stdx::clear_error();
    return out;
}

/// 前缀/后缀判断。
bool starts_with(std::string_view s, std::string_view prefix);
bool ends_with(std::string_view s, std::string_view suffix);

/// 若匹配则就地剥离 prefix/suffix 并返回 true，否则不修改 s 并返回 false。
bool strip_prefix(std::string_view& s, std::string_view prefix);
bool strip_suffix(std::string_view& s, std::string_view suffix);

/// 是否包含 needle（needle 为空时返回 true）。
bool contains(std::string_view s, std::string_view needle);

/// 非重叠出现次数；needle 为空时写入错误并返回 0。
std::size_t count(std::string_view s, std::string_view needle);

/// 将 from 的全部 / 首次出现替换为 to；from 为空时写入错误并返回原串副本。
std::string replace(std::string_view s, std::string_view from, std::string_view to);
std::string replace_first(std::string_view s, std::string_view from, std::string_view to);

/// UTF-8 码点级操作。非法字节按单字节处理，不抛异常、不越界。
std::size_t utf8_length(std::string_view s);
std::string utf8_substr(std::string_view s, std::size_t start,
                        std::size_t count = std::string_view::npos);
std::vector<std::string> utf8_chars(std::string_view s);
std::string utf8_reverse(std::string_view s);

/// 最近一次 stdx 操作失败的描述（等价于 stdx::get_error()，线程独立）。
std::string get_error();

/// 清空当前线程的错误状态（等价于 stdx::clear_error()）。
void clear_error();

}   // namespace stdx::str
