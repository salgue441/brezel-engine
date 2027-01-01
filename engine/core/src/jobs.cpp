#include "brezel/core/jobs.hpp"

#include <utility>

namespace brezel {

JobSystem::JobSystem(u32 worker_count) {
    if (worker_count == 0) {
        const u32 hardware = std::thread::hardware_concurrency();
        worker_count = hardware > 1 ? hardware - 1 : 1;
    }
    workers_.reserve(worker_count);
    for (u32 i = 0; i < worker_count; ++i) workers_.emplace_back([this] { worker_loop(); });
}

JobSystem::~JobSystem() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    cv_.notify_all();
    for (auto& worker : workers_) worker.join(); // workers leave only once the queue is empty
}

void JobSystem::run(std::function<void()> job, JobCounter* counter) {
    if (counter) counter->pending_.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard lock(mutex_);
        queue_.push_back(Job{std::move(job), counter});
    }
    cv_.notify_one();
}

void JobSystem::execute(Job& job) {
    job.fn();
    if (job.counter && job.counter->pending_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        // Take the lock before notifying so a waiter that just saw a non-zero count cannot miss the wake-up.
        { std::lock_guard lock(mutex_); }
        cv_.notify_all();
    }
}

void JobSystem::wait(JobCounter& counter) {
    std::unique_lock lock(mutex_);
    for (;;) {
        cv_.wait(lock, [&] { return counter.done() || !queue_.empty(); });
        if (counter.done()) return;

        Job job = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();
        execute(job);
        lock.lock();
    }
}

void JobSystem::worker_loop() {
    std::unique_lock lock(mutex_);
    for (;;) {
        cv_.wait(lock, [&] { return stopping_ || !queue_.empty(); });
        if (queue_.empty()) return; // stopping, and nothing left to finish

        Job job = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();
        execute(job);
        lock.lock();
    }
}

} // namespace brezel
