// 单任务定时器（stdx::Timer）。
//
// 支持一次性延迟和周期任务。内部使用 steady_clock，避免系统时间调整影响定时间隔。
// start_once() / start_interval() 会先停止并等待旧任务结束，然后重新启动；
// stop() 会唤醒工作线程并等待其退出，因此定时器回调执行期间调用 stop() 会等待回调返回。
//
// 本类不可拷贝。回调不应调用本对象的 start_once()、start_interval() 或 stop()，
// 否则可能因等待当前工作线程而阻塞。回调抛出的异常不会终止进程，可通过 get_error() 获取。
#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "stdx/error.h"

namespace stdx {

/// 单任务定时器。时间参数使用毫秒，内部按稳定时钟调度。
class Timer {
public:
    using Task = std::function<void()>;
    using Clock = std::chrono::steady_clock;
    using Duration = std::chrono::milliseconds;

    explicit Timer(Task task);
    ~Timer();

    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;

    /// 延迟 delay 后执行一次。重复调用会先停止当前定时再重新计时。
    /// delay 为负或任务为空时写入 stdx::get_error() 并返回 false。
    bool start_once(Duration delay);

    /// 每隔 interval 重复执行；启动后不会立即执行，第一次触发在 interval 之后。
    /// interval 必须大于 0，否则写入 stdx::get_error() 并返回 false。
    bool start_interval(Duration interval);

    /// 停止定时并等待正在执行的回调结束。可重复调用。
    void stop();

    /// 定时器是否处于运行状态（回调执行期间仍视为运行）。
    bool running() const;

    /// 最近一次回调抛出的异常描述（UTF-8），空串表示没有回调异常。
    /// 该错误保存在定时器对象中，与线程独立的 stdx::get_error() 不同。
    std::string get_error() const;

    /// 清空回调异常描述。
    void clear_error();

private:
    bool start(Duration delay, Duration interval, bool repeat);
    void worker_loop(Duration delay, Duration interval, bool repeat);
    void stop_locked();
    void record_error(std::string message);

    Task task_;
    mutable std::mutex state_mutex_;
    std::condition_variable cv_;
    std::thread worker_;
    std::mutex lifecycle_mutex_;
    bool running_ = false;
    std::string error_;
};

}   // namespace stdx
