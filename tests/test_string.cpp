#include "stdx/string.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

int main()
{
    using stdx::str::contains;
    using stdx::str::count;
    using stdx::str::ends_with;
    using stdx::str::join;
    using stdx::str::replace;
    using stdx::str::replace_first;
    using stdx::str::split;
    using stdx::str::split_once;
    using stdx::str::starts_with;
    using stdx::str::strip_prefix;
    using stdx::str::strip_suffix;
    using stdx::str::to_lower;
    using stdx::str::to_upper;
    using stdx::str::trim;
    using stdx::str::trim_left;
    using stdx::str::trim_right;
    using stdx::str::iequals;

    // 大小写与 ASCII 比较（UTF-8 中文原样保留）
    assert(to_lower("HeLLo, 世界!") == "hello, 世界!");
    assert(to_upper("HeLLo, 世界!") == "HELLO, 世界!");
    assert(iequals("AbC-你好", "aBc-你好"));
    assert(!iequals("abc", "abd"));
    assert(!iequals("abc", "abcd"));
    std::printf("[ok] to_lower / to_upper / iequals\n");

    // 空白修剪
    assert(trim(" \t\n hello \r\v\f ") == "hello");
    assert(trim_left(" \t hello  ") == "hello  ");
    assert(trim_right("  hello \t\n") == "  hello");
    assert(trim("   \t\r\n") == "");
    assert(trim("") == "");
    assert(trim("  你好 \n") == "你好");
    std::printf("[ok] trim / trim_left / trim_right\n");

    // split
    {
        const auto v = split("a,b,,c,", ',');
        assert((v == std::vector<std::string>{"a", "b", "", "c", ""}));
        const auto w = split("a,b,,c,", ',', false);
        assert((w == std::vector<std::string>{"a", "b", "c"}));
        assert((split("", ',') == std::vector<std::string>{""}));
        assert(split("", ',', false).empty());
        assert((split("a::b:::c", "::") == std::vector<std::string>{"a", "b", ":c"}));
        assert((split("你好,世界", ',') == std::vector<std::string>{"你好", "世界"}));
        assert((split("你好::世界", "::") == std::vector<std::string>{"你好", "世界"}));

        stdx::clear_error();
        assert(split("a,b", "").empty());
        assert(!stdx::str::get_error().empty());
        assert(stdx::get_error() == stdx::str::get_error());
    }
    std::printf("[ok] split\n");

    // split_once
    {
        std::string left, right;
        assert(split_once("key=value=extra", '=', left, right));
        assert(left == "key" && right == "value=extra");
        assert(split_once("name::张三::18", "::", left, right));
        assert(left == "name" && right == "张三::18");
        assert(!split_once("no-delim", '=', left, right));
        assert(left == "no-delim" && right.empty());
        assert(split_once("=value", '=', left, right) && left.empty() && right == "value");
        assert(!split_once("abc", "", left, right));
        assert(!stdx::str::get_error().empty());
    }
    std::printf("[ok] split_once\n");

    // join
    {
        const std::vector<std::string> parts{"a", "b", "c"};
        assert(join(parts, ", ") == "a, b, c");
        assert(join(parts, "") == "abc");
        const std::vector<std::string_view> views{"你", "好"};
        assert(join(views, "-") == "你-好");
        assert(join(std::initializer_list<std::string_view>{"x", "y"}, "::") == "x::y");
        assert(join(std::vector<std::string>{}, ",") == "");
        assert(join(std::vector<std::string>{"only"}, ",") == "only");
        const auto roundtrip = split(join(parts, "::"), "::");
        assert(roundtrip == parts);
        assert(stdx::get_error().empty());
    }
    std::printf("[ok] join\n");

    // 前缀/后缀
    {
        std::string_view sv = "prefix-body-suffix";
        assert(starts_with(sv, "prefix"));
        assert(!starts_with(sv, "prefx"));
        assert(ends_with(sv, "suffix"));
        assert(!ends_with(sv, "suffi"));
        assert(starts_with(sv, "") && ends_with(sv, ""));

        assert(strip_prefix(sv, "prefix"));
        assert(sv == "-body-suffix");
        assert(strip_prefix(sv, ""));
        assert(!strip_prefix(sv, "nope"));
        assert(sv == "-body-suffix");
        assert(strip_suffix(sv, "suffix"));
        assert(sv == "-body-");
        assert(!strip_suffix(sv, "suffix"));
        assert(sv == "-body-");
        assert(stdx::get_error().empty());
    }
    std::printf("[ok] starts_with / ends_with / strip_prefix / strip_suffix\n");

    // contains / count / replace
    {
        assert(contains("hello world", "world"));
        assert(contains("abc", ""));
        assert(!contains("abc", "d"));
        assert(count("aaaa", "aa") == 2);   // 非重叠
        assert(count("abc", "") == 0);
        assert(!stdx::str::get_error().empty());
        stdx::clear_error();
        assert(count("", "a") == 0);
        assert(stdx::str::get_error().empty());

        assert(replace("a-b-c", "-", "+") == "a+b+c");
        assert(replace("aaaa", "aa", "b") == "bb");
        assert(replace("a,b", ",", "") == "ab");
        assert(replace("abc", "x", "y") == "abc");
        assert(replace_first("a-b-c", "-", "+") == "a+b-c");
        assert(replace_first("abc", "x", "y") == "abc");
        assert(replace("你好世界", "世界", "C++") == "你好C++");

        stdx::str::clear_error();
        assert(replace("abc", "", "x") == "abc");
        assert(!stdx::str::get_error().empty());
        assert(replace_first("abc", "", "x") == "abc");
        assert(!stdx::str::get_error().empty());
    }
    std::printf("[ok] contains / count / replace / replace_first\n");

    // UTF-8 码点级操作
    {
        const std::string text = "a你😀b";
        assert(stdx::str::utf8_length(text) == 4);
        assert(stdx::str::utf8_substr(text, 1, 2) == "你😀");
        assert(stdx::str::utf8_substr(text, 0, 1) == "a");
        assert(stdx::str::utf8_substr(text, 3) == "b");
        assert(stdx::str::utf8_substr(text, 10).empty());
        assert(stdx::str::utf8_substr(text, 1, 0).empty());
        assert(stdx::str::utf8_substr(text, 1, 100) == "你😀b");
        assert((stdx::str::utf8_chars(text) ==
                std::vector<std::string>{"a", "你", "😀", "b"}));
        assert(stdx::str::utf8_reverse(text) == "b😀你a");
        assert(stdx::str::utf8_reverse("😀") == "😀");
        assert(stdx::str::utf8_length("") == 0);
        assert(stdx::str::utf8_substr("", 0).empty());
        // 非法字节按单字节退化，不越界
        const std::string bad("\xe4\x28\xa0", 3);
        assert(stdx::str::utf8_length(bad) == 3);
        assert(stdx::str::utf8_reverse(bad) == std::string("\xa0\x28\xe4", 3));
        assert(stdx::get_error().empty());
    }
    std::printf("[ok] utf8_length / utf8_substr / utf8_chars / utf8_reverse\n");

    return 0;
}
