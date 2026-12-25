#include "stdx/buffer.h"

#include <algorithm>

namespace stdx {

void Buffer::append(std::string_view data)
{
    append(data.data(), data.size());
}

void Buffer::append(const void* data, std::size_t size)
{
    if (data == nullptr || size == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    data_.append(static_cast<const char*>(data), size);
}

std::size_t Buffer::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.size();
}

void Buffer::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    data_.clear();
}

void Buffer::remove(std::size_t start, std::size_t count)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (start >= data_.size()) {
        return;
    }
    count = (std::min)(count, data_.size() - start);
    data_.erase(start, count);
}

std::size_t Buffer::find(std::string_view pattern, std::size_t start) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (start > data_.size()) {
        return std::string::npos;
    }
    return data_.find(pattern, start);
}

std::string Buffer::take(std::size_t count)
{
    std::lock_guard<std::mutex> lock(mutex_);
    count = (std::min)(count, data_.size());
    std::string out = data_.substr(0, count);
    data_.erase(0, count);
    return out;
}

std::string Buffer::str() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

}   // namespace stdx
