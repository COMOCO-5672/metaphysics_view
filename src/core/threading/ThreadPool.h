#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <vector>

namespace Metaphysics
{

class ThreadPool
{
public:
    explicit ThreadPool(size_t workerCount = 0);
    ~ThreadPool();

    ThreadPool(const ThreadPool &) = delete;
    ThreadPool &operator=(const ThreadPool &) = delete;

    template <typename Func, typename... Args>
    auto Enqueue(Func &&func, Args &&...args)
        -> std::future<std::invoke_result_t<Func, Args...>>
    {
        using ReturnType = std::invoke_result_t<Func, Args...>;
        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<Func>(func), std::forward<Args>(args)...));

        std::future<ReturnType> future = task->get_future();
        {
            std::lock_guard<std::mutex> lock(m_queue_mutex_);
            if (m_stopping_) {
                return future;
            }
            m_tasks_.emplace([task]() { (*task)(); });
        }
        m_condition_.notify_one();
        return future;
    }

    void Shutdown();
    size_t GetWorkerCount() const { return m_workers_.size(); }
    size_t GetPendingTaskCount() const;

private:
    void workerLoop();

private:
    std::vector<std::thread> m_workers_;
    std::queue<std::function<void()>> m_tasks_;
    mutable std::mutex m_queue_mutex_;
    std::condition_variable m_condition_;
    bool m_stopping_ = false;
};

} // namespace Metaphysics
