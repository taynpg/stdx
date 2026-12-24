#include "stdx/string.h"

#include <algorithm>
#include <iterator>

namespace stdx::str {

namespace {

constexpr std::string_view kAsciiSpace = " \t\n\r\v\f";

constexpr char ascii_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

constexpr char ascii_upper(char c)
{
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

/// UTF-8 单个码点的字节长度；非法序列退化为 1 字节。
std::size_t char_len(std::string_view s, std::size_t pos)
{
    const auto lead = static_cast<unsigned char>(s[pos]);
    std::size_t len = 1;
    if (lead < 0x80) {
        len = 1;
    } else if ((lead & 0xE0) == 0xC0) {
        len = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        len = 3;
    } else if ((lead & 0xF8) == 0xF0) {
        len = 4;
    } else {
        return 1;
    }

    if (pos + len > s.size()) {
        return 1;
    }
    for (std::size_t i = 1; i < len; ++i) {
        if ((static_cast<unsigned char>(s[pos + i]) & 0xC0) != 0x80) {
            return 1;
        }
    }
    return len;
}

}   // namespace

std::string to_lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out) {
        c = ascii_lower(c);
    }
    clear_error();
    return out;
}

std::string to_upper(std::string_view s)
{
    std::string out(s);
    for (char& c : out) {
        c = ascii_upper(c);
    }
    clear_error();
    return out;
}

bool iequals(std::string_view a, std::string_view b)
{
    const bool eq = a.size() == b.size() &&
                    std::equal(a.begin(), a.end(), b.begin(),
                               [](char x, char y) { return ascii_lower(x) == ascii_lower(y); });
    clear_error();
    return eq;
}

std::string trim_left(std::string_view s)
{
    const std::size_t pos = s.find_first_not_of(kAsciiSpace);
    clear_error();
    return (pos == std::string_view::npos) ? std::string() : std::string(s.substr(pos));
}

std::string trim_right(std::string_view s)
{
    const std::size_t pos = s.find_last_not_of(kAsciiSpace);
    clear_error();
    return (pos == std::string_view::npos) ? std::string()
                                           : std::string(s.substr(0, pos + 1));
}

std::string trim(std::string_view s)
{
    const std::size_t first = s.find_first_not_of(kAsciiSpace);
    clear_error();
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = s.find_last_not_of(kAsciiSpace);
    return std::string(s.substr(first, last - first + 1));
}

std::vector<std::string> split(std::string_view s, char delim, bool keep_empty)
{
    return split(s, std::string_view(&delim, 1), keep_empty);
}

std::vector<std::string> split(std::string_view s, std::string_view delim, bool keep_empty)
{
    if (delim.empty()) {
        detail::set_error("split: 分隔符不能为空");
        return {};
    }

    std::vector<std::string> out;
    std::size_t pos = 0;
    for (;;) {
        const std::size_t next = s.find(delim, pos);
        const std::string_view token = (next == std::string_view::npos)
                                           ? s.substr(pos)
                                           : s.substr(pos, next - pos);
        if (keep_empty || !token.empty()) {
            out.emplace_back(token);
        }
        if (next == std::string_view::npos) {
            break;
        }
        pos = next + delim.size();
    }

    clear_error();
    return out;
}

bool split_once(std::string_view s, char delim, std::string& left, std::string& right)
{
    return split_once(s, std::string_view(&delim, 1), left, right);
}

bool split_once(std::string_view s, std::string_view delim, std::string& left, std::string& right)
{
    if (delim.empty()) {
        detail::set_error("split_once: 分隔符不能为空");
        left.clear();
        right.clear();
        return false;
    }

    const std::size_t pos = s.find(delim);
    if (pos == std::string_view::npos) {
        left.assign(s.data(), s.size());
        right.clear();
        clear_error();
        return false;
    }

    left.assign(s.data(), pos);
    right.assign(s.data() + pos + delim.size(), s.size() - pos - delim.size());
    clear_error();
    return true;
}

bool starts_with(std::string_view s, std::string_view prefix)
{
    const bool ok = s.size() >= prefix.size() &&
                    s.compare(0, prefix.size(), prefix) == 0;
    clear_error();
    return ok;
}

bool ends_with(std::string_view s, std::string_view suffix)
{
    const bool ok = s.size() >= suffix.size() &&
                    s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    clear_error();
    return ok;
}

bool strip_prefix(std::string_view& s, std::string_view prefix)
{
    if (!starts_with(s, prefix)) {
        return false;
    }
    s.remove_prefix(prefix.size());
    clear_error();
    return true;
}

bool strip_suffix(std::string_view& s, std::string_view suffix)
{
    if (!ends_with(s, suffix)) {
        return false;
    }
    s.remove_suffix(suffix.size());
    clear_error();
    return true;
}

bool contains(std::string_view s, std::string_view needle)
{
    const bool ok = s.find(needle) != std::string_view::npos;
    clear_error();
    return ok;
}

std::size_t count(std::string_view s, std::string_view needle)
{
    if (needle.empty()) {
        detail::set_error("count: 子串不能为空");
        return 0;
    }

    std::size_t n = 0;
    std::size_t pos = 0;
    while ((pos = s.find(needle, pos)) != std::string_view::npos) {
        ++n;
        pos += needle.size();
    }
    clear_error();
    return n;
}

std::string replace(std::string_view s, std::string_view from, std::string_view to)
{
    if (from.empty()) {
        detail::set_error("replace: 被替换子串不能为空");
        return std::string(s);
    }

    std::string out;
    std::size_t pos = 0;
    for (;;) {
        const std::size_t next = s.find(from, pos);
        if (next == std::string_view::npos) {
            out.append(s.substr(pos));
            break;
        }
        out.append(s.substr(pos, next - pos));
        out.append(to.data(), to.size());
        pos = next + from.size();
    }
    clear_error();
    return out;
}

std::string replace_first(std::string_view s, std::string_view from, std::string_view to)
{
    if (from.empty()) {
        detail::set_error("replace_first: 被替换子串不能为空");
        return std::string(s);
    }

    const std::size_t pos = s.find(from);
    clear_error();
    if (pos == std::string_view::npos) {
        return std::string(s);
    }

    std::string out;
    out.reserve(s.size() - from.size() + to.size());
    out.append(s.substr(0, pos));
    out.append(to.data(), to.size());
    out.append(s.substr(pos + from.size()));
    return out;
}

std::size_t utf8_length(std::string_view s)
{
    std::size_t n = 0;
    for (std::size_t p = 0; p < s.size();) {
        p += char_len(s, p);
        ++n;
    }
    clear_error();
    return n;
}

std::string utf8_substr(std::string_view s, std::size_t start, std::size_t count)
{
    if (count == 0) {
        clear_error();
        return {};
    }

    std::size_t byte_start = std::string_view::npos;
    std::size_t byte_end = 0;
    std::size_t idx = 0;
    for (std::size_t p = 0; p < s.size();) {
        const std::size_t len = char_len(s, p);
        if (idx >= start) {
            if (byte_start == std::string_view::npos) {
                byte_start = p;
            }
            byte_end = p + len;
            if (count != std::string_view::npos && idx - start + 1 >= count) {
                break;
            }
        }
        p += len;
        ++idx;
    }
    clear_error();
    if (byte_start == std::string_view::npos) {
        return {};
    }
    return std::string(s.substr(byte_start, byte_end - byte_start));
}

std::vector<std::string> utf8_chars(std::string_view s)
{
    std::vector<std::string> out;
    for (std::size_t p = 0; p < s.size();) {
        const std::size_t len = char_len(s, p);
        out.emplace_back(s.substr(p, len));
        p += len;
    }
    clear_error();
    return out;
}

std::string utf8_reverse(std::string_view s)
{
    const std::vector<std::string> chars = utf8_chars(s);
    std::string out;
    for (auto it = chars.rbegin(); it != chars.rend(); ++it) {
        out.append(*it);
    }
    clear_error();
    return out;
}

std::string get_error()
{
    return stdx::get_error();
}

void clear_error()
{
    stdx::clear_error();
}

}   // namespace stdx::str
