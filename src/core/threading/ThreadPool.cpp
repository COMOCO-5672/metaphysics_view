#include "ThreadPool.h"

#include <algorithm>

namespace Metaphysics
{

ThreadPool::ThreadPool(size_t workerCount)
{
    if (workerCount == 0) {
        const unsigned int hw = std::thread::hardware_concurrency();
        workerCount = std::clamp<size_t>(hw > 1 ? hw - 1 : 2, 2u, 6u);
    }

    m_workers_.reserve(workerCount);
    for (size_t i = 0; i < workerCount; ++i) {
        m_workers_.emplace_back(&ThreadPool::workerLoop, this);
    }
}

ThreadPool::~ThreadPool()
{
    Shutdown();
}

void ThreadPool::Shutdown()
{
    {
        std::lock_guard<std::mutex> lock(m_queue_mutex_);
        if (m_stopping_) {
            return;
        }
        m_stopping_ = true;
    }
    m_condition_.notify_all();

    for (auto &worker : m_workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    m_workers_.clear();
}

size_t ThreadPool::GetPendingTaskCount() const
{
    std::lock_guard<std::mutex> lock(m_queue_mutex_);
    return m_tasks_.size();
}

void ThreadPool::workerLoop()
{
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(m_queue_mutex_);
            m_condition_.wait(lock, [this]() { return m_stopping_ || !m_tasks_.empty(); });
            if (m_stopping_ && m_tasks_.empty()) {
                return;
            }
            task = std::move(m_tasks_.front());
            m_tasks_.pop();
        }

        if (task) {
            task();
        }
    }
}

} // namespace Metaphysics
