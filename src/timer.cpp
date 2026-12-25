#include "stdx/timer.h"

#include "stdx/encoding.h"

#include <exception>
#include <string>
#include <utility>

namespace stdx {

Timer::Timer(Task task) : task_(std::move(task))
{
    clear_error();
}

Timer::~Timer()
{
    stop();
}

bool Timer::start_once(Duration delay)
{
    return start(delay, delay, false);
}

bool Timer::start_interval(Duration interval)
{
    return start(interval, interval, true);
}

void Timer::stop()
{
    std::lock_guard<std::mutex> lifecycle(lifecycle_mutex_);
    stop_locked();
    clear_error();
}

bool Timer::running() const
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    return running_;
}

std::string Timer::get_error() const
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    return error_;
}

void Timer::clear_error()
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    error_.clear();
}

bool Timer::start(Duration delay, Duration interval, bool repeat)
{
    std::lock_guard<std::mutex> lifecycle(lifecycle_mutex_);
    clear_error();
    stop_locked();

    if (!task_) {
        detail::set_error("Timer task is empty");
        return false;
    }
    if (delay.count() < 0 || (repeat && interval.count() <= 0)) {
        detail::set_error("Timer delay must be non-negative and interval must be positive");
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        running_ = true;
        error_.clear();
    }
    try {
        worker_ = std::thread(&Timer::worker_loop, this, delay, interval, repeat);
    } catch (const std::exception& e) {
        std::lock_guard<std::mutex> lock(state_mutex_);
        running_ = false;
        detail::set_error(encoding::auto_to_utf8(e.what()));
        return false;
    }
    return true;
}

void Timer::stop_locked()
{
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        running_ = false;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void Timer::worker_loop(Duration delay, Duration interval, bool repeat)
{
    auto next = Clock::now() + delay;
    for (;;) {
        Task task;
        {
            std::unique_lock<std::mutex> lock(state_mutex_);
            if (cv_.wait_until(lock, next) != std::cv_status::timeout || !running_) {
                return;
            }
            task = task_;
        }

        try {
            if (task) {
                task();
            }
        } catch (const std::exception& e) {
            record_error(encoding::auto_to_utf8(e.what()));
        } catch (...) {
            record_error("Timer callback threw a non-std::exception");
        }

        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (!running_ || !repeat) {
                running_ = false;
                return;
            }
        }

        const auto now = Clock::now();
        next += interval;
        if (next <= now) {
            // 跳过已错过的周期，避免补偿式密集触发
            next = now + interval;
        }
    }
}

void Timer::record_error(std::string message)
{
    std::lock_guard<std::mutex> lock(state_mutex_);
    error_ = std::move(message);
}

}   // namespace stdx
