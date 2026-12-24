// 二进制资源嵌入运行时（命名空间 stdx::iner）。
//
// 配合 cmake/stdx_iner.cmake 使用：构建期把图片、配置、字体等任意文件
// 编译进目标，运行时按虚拟路径读取，或直接访问生成的符号。
//
//     #include <stdx/iner.h>
//     #include <stdx_iner_resources.h>   // 构建期自动生成
//
//     if (auto r = stdx::iner::Read("images/logo.png")) {
//         fwrite(r->bytes(), 1, r->size, stdout);
//     }
//     stdx::iner::Exists("config/app.json");
//     for (auto& p : stdx::iner::List()) { ... }
//
// 生成的头文件还声明固定符号（零查找开销）：
//     stdx::iner::embedded::images_logo_png        // const unsigned char[]
//     stdx::iner::embedded::images_logo_png_size   // const unsigned long long
//
// 注意：注册表位于最终可执行模块内。资源嵌入某个 exe / 共享库时，
// 需在同一模块内调用 stdx::iner::Read 查找。
//
// SPDX-License-Identifier: MIT
#ifndef STDX_INER_H
#define STDX_INER_H

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "stdx/string.h"

namespace stdx::iner {

// 非拥有式资源视图。引用的字节位于只读静态存储，程序整个生命周期有效。
struct Resource {
    const std::byte* data = nullptr;
    std::size_t size = 0;
    const char* path = nullptr;   // 归一化后的虚拟路径，命中时非空

    const unsigned char* bytes() const noexcept {
        return reinterpret_cast<const unsigned char*>(data);
    }
    std::string_view as_string_view() const noexcept {
        return std::string_view(reinterpret_cast<const char*>(data), size);
    }
};

namespace detail {

struct Entry {
    const std::byte* data = nullptr;
    std::size_t size = 0;
    std::string path;
};

// inline 函数内的函数局部静态：header-only 实现在每个可执行模块内共享
// 唯一注册表，避免静态初始化顺序问题。
inline std::mutex& RegistryMutex() {
    static std::mutex mutex;
    return mutex;
}

inline std::unordered_map<std::string, Entry>& ExactTable() {
    static std::unordered_map<std::string, Entry> table;
    return table;
}

inline std::unordered_map<std::string, std::string>& LowerTable() {
    static std::unordered_map<std::string, std::string> table;
    return table;
}

inline std::string Normalize(std::string_view path) {
    // 所有平台均接受反斜杠并视作 '/'，折叠重复斜杠、去掉首尾斜杠。
    std::string collapsed;
    collapsed.reserve(path.size());
    bool last_slash = true;   // 同时吞掉开头的 '/'
    for (char c : path) {
        if (c == '\\') {
            c = '/';
        }
        if (c == '/') {
            if (!last_slash) {
                collapsed.push_back('/');
            }
            last_slash = true;
        } else {
            collapsed.push_back(c);
            last_slash = false;
        }
    }
    if (!collapsed.empty() && collapsed.back() == '/') {
        collapsed.pop_back();
    }
    return collapsed;
}

inline const Entry* LookupLocked(std::string_view path) {
    const std::string normalized = Normalize(path);
    auto& exact = ExactTable();
    auto it = exact.find(normalized);
    if (it != exact.end()) {
        return &it->second;
    }
    // 精确匹配失败时回退到 ASCII 大小写不敏感匹配，兼容大小写不敏感文件系统。
    auto& lower = LowerTable();
    auto lower_it = lower.find(stdx::str::to_lower(normalized));
    if (lower_it != lower.end()) {
        auto exact_it = exact.find(lower_it->second);
        if (exact_it != exact.end()) {
            return &exact_it->second;
        }
    }
    return nullptr;
}

// 由生成的 translation unit 在静态初始化期间调用，非公开 API。
inline void RegisterResource(const char* path,
                             const std::byte* data,
                             std::size_t size) {
    if (path == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(RegistryMutex());
    std::string normalized = Normalize(path);
    ExactTable()[normalized] = Entry{data, size, normalized};
    LowerTable()[stdx::str::to_lower(normalized)] = normalized;
}

}   // namespace detail

// 按虚拟路径查找资源（如 "images/logo.png"）；不存在返回 std::nullopt。
inline std::optional<Resource> Read(std::string_view path) {
    std::lock_guard<std::mutex> lock(detail::RegistryMutex());
    const detail::Entry* entry = detail::LookupLocked(path);
    if (entry == nullptr) {
        return std::nullopt;
    }
    return Resource{entry->data, entry->size, entry->path.c_str()};
}

// Read 的显式别名。
inline std::optional<Resource> ReadIner(std::string_view path) {
    return Read(path);
}

// 是否存在指定虚拟路径的资源。
inline bool Exists(std::string_view path) {
    std::lock_guard<std::mutex> lock(detail::RegistryMutex());
    return detail::LookupLocked(path) != nullptr;
}

// 列出全部虚拟路径（升序）。
inline std::vector<std::string> List() {
    std::lock_guard<std::mutex> lock(detail::RegistryMutex());
    std::vector<std::string> paths;
    paths.reserve(detail::ExactTable().size());
    for (const auto& kv : detail::ExactTable()) {
        paths.push_back(kv.first);
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}

}   // namespace stdx::iner

#endif  // STDX_INER_H
