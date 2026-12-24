// 线程安全字节缓冲区（stdx::Buffer）。
//
// 典型场景：一边收网络/管道数据（append），一边找分隔符（find）、取帧（take）。
// 不可拷贝；每个方法内部持锁、线程安全，但多方法组合操作不具原子性，
// 需要整体原子性时在外部加锁。
#pragma once

#include <cstddef>
#include <mutex>
#include <string>
#include <string_view>

namespace stdx {

class Buffer {
public:
    Buffer() = default;

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    /// 追加数据（线程安全）。
    void append(std::string_view data);
    void append(const void* data, std::size_t size);

    /// 当前字节数。
    std::size_t size() const;

    /// 清空。
    void clear();

    /// 删除 [start, start + count) 区间，越界部分自动收敛到实际长度。
    void remove(std::size_t start, std::size_t count);

    /// 从 start 起查找子串首次出现下标；找不到返回 std::string::npos。
    std::size_t find(std::string_view pattern, std::size_t start = 0) const;

    /// 取出并删除前 count 字节并返回；count 超过实际长度则取全部。
    std::string take(std::size_t count);

    /// 拷贝出当前全部内容（不清空）。
    std::string str() const;

private:
    mutable std::mutex mutex_;
    std::string data_;
};

}   // namespace stdx
