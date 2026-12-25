#include "stdx/error.h"
#include "stdx/thread_pool.h"
#include "stdx/timer.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

int main()
{
    // ThreadPool: 并发任务、参数转发、返回值与异常传播
    {
        stdx::ThreadPool pool(4);
        std::atomic<int> executed{0};
        std::vector<std::future<int>> results;
        for (int i = 0; i < 100; ++i) {
            results.push_back(pool.enqueue([&executed](int n) {
                executed.fetch_add(1);
                return n * 2;
            }, i));
        }
        for (int i = 0; i < 100; ++i) {
            assert(results[static_cast<std::size_t>(i)].get() == i * 2);
        }
        assert(executed.load() == 100);
        assert(stdx::get_error().empty());

        auto move_only = std::make_unique<int>(42);
        auto moved = pool.enqueue([p = std::move(move_only)] { return *p; });
        assert(moved.get() == 42);

        auto bad = pool.enqueue([]() -> int { throw std::runtime_error("task failed"); });
        bool caught = false;
        try {
            (void)bad.get();
        } catch (const std::runtime_error& e) {
            caught = std::string(e.what()) == "task failed";
        }
        assert(caught);

        pool.shutdown();
        auto rejected = pool.enqueue([] {});
        assert(!stdx::get_error().empty());
        bool rejected_threw = false;
        try {
            (void)rejected.get();
        } catch (const std::runtime_error&) {
            rejected_threw = true;
        }
        assert(rejected_threw);
        pool.shutdown();   // 幂等
    }
    std::printf("[ok] ThreadPool enqueue / shutdown / error\n");

    // ThreadPool: worker_count 为 0 时报错
    {
        stdx::clear_error();
        bool threw = false;
        try {
            stdx::ThreadPool invalid(0);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        assert(threw && !stdx::get_error().empty());
    }
    std::printf("[ok] ThreadPool invalid worker count\n");

    // Timer: 一次性延迟
    {
        std::promise<int> done;
        auto future = done.get_future();
        stdx::Timer timer([&done] { done.set_value(1); });
        assert(timer.start_once(20ms));
        assert(timer.running());
        assert(future.wait_for(2s) == std::future_status::ready);
        assert(future.get() == 1);
        timer.stop();
        assert(!timer.running());
    }
    std::printf("[ok] Timer start_once\n");

    // Timer: stop 取消未触发的一次性任务
    {
        std::atomic<int> count{0};
        stdx::Timer timer([&count] { count.fetch_add(1); });
        assert(timer.start_once(500ms));
        timer.stop();
        std::this_thread::sleep_for(30ms);
        assert(count.load() == 0);
        timer.stop();   // 幂等
    }
    std::printf("[ok] Timer stop cancels pending task\n");

    // Timer: 周期任务与停止
    {
        std::atomic<int> count{0};
        stdx::Timer timer([&count] { count.fetch_add(1); });
        assert(timer.start_interval(10ms));
        std::this_thread::sleep_for(70ms);
        timer.stop();
        const int after_stop = count.load();
        assert(after_stop >= 2);
        std::this_thread::sleep_for(40ms);
        assert(count.load() == after_stop);
        assert(!timer.running());
    }
    std::printf("[ok] Timer start_interval / stop\n");

    // Timer: 回调异常不终止进程，错误可通过 get_error 获取
    {
        stdx::Timer timer([] { throw std::runtime_error("timer boom"); });
        assert(timer.start_once(10ms));
        std::this_thread::sleep_for(80ms);
        assert(!timer.get_error().empty());
        assert(!timer.running());
        timer.clear_error();
        assert(timer.get_error().empty());
    }
    std::printf("[ok] Timer callback exception\n");

    // Timer: 非法参数与空回调
    {
        stdx::Timer timer([] {});
        stdx::clear_error();
        assert(!timer.start_interval(0ms));
        assert(!stdx::get_error().empty());
        assert(!timer.start_once(-1ms));
        assert(!stdx::get_error().empty());

        stdx::Timer empty(nullptr);
        stdx::clear_error();
        assert(!empty.start_once(1ms));
        assert(!stdx::get_error().empty());
    }
    std::printf("[ok] Timer invalid arguments\n");

    return 0;
}
