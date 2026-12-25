// 固定大小线程池（stdx::ThreadPool）。
//
// 线程池创建后启动固定数量的工作线程，任务通过 enqueue() 提交并返回
// std::future。shutdown() 会拒绝新任务、等待队列中已有任务执行完毕后退出；
// 析构函数自动调用 shutdown()。
//
// 任务抛出的异常会保存到对应 future 中，由调用方通过 get() 获取。
// 本类不可拷贝；shutdown() 可重复调用，但不应从线程池工作线程内调用。
#pragma once

#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "stdx/error.h"

namespace stdx {

/// 固定大小线程池。任务异常通过 future 传递，不跨线程读取错误状态。
class ThreadPool {
public:
    explicit ThreadPool(std::size_t worker_count);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    /// 提交任务并返回 future。shutdown() 后提交会得到一个携带异常的就绪 future，
    /// 同时向调用线程写入 stdx::get_error()。
    template <class F, class... Args>
    auto enqueue(F&& f, Args&&... args)
        -> std::future<std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>>;

    /// 拒绝新任务并等待队列中已有任务全部执行完毕。可重复调用。
    void shutdown();

private:
    using Task = std::function<void()>;

    void worker_loop();

    std::vector<std::thread> workers_;
    std::queue<Task> tasks_;
    std::mutex queue_mutex_;
    std::condition_variable condition_;
    std::mutex lifecycle_mutex_;
    bool stopping_ = false;
};

template <class F, class... Args>
auto ThreadPool::enqueue(F&& f, Args&&... args)
    -> std::future<std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>>
{
    using return_type = std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>;

    auto task = std::make_shared<std::packaged_task<return_type()>>(
        [fn = std::forward<F>(f),
         values = std::tuple<std::decay_t<Args>...>(std::forward<Args>(args)...)]() mutable -> return_type {
            return std::apply(std::move(fn), std::move(values));
        });

    std::future<return_type> result = task->get_future();
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        if (stopping_) {
            const char* message = "enqueue on stopped ThreadPool";
            detail::set_error(message);
            std::promise<return_type> rejected;
            rejected.set_exception(std::make_exception_ptr(std::runtime_error(message)));
            return rejected.get_future();
        }
        tasks_.emplace([task] { (*task)(); });
    }
    condition_.notify_one();
    clear_error();
    return result;
}

}   // namespace stdx
