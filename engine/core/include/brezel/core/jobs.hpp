#pragma once

#include "brezel/core/types.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace brezel {

// Counts jobs that were submitted with it and have not finished. Wait on it with JobSystem::wait.
class JobCounter {
public:
    bool done() const { return pending_.load(std::memory_order_acquire) == 0; }

private:
    friend class JobSystem;
    std::atomic<u32> pending_{0};
};

// A pool of worker threads fed from one shared queue. Simple on purpose: one lock around the queue is plenty for the
// job counts M2 to M4 produce; switch to per-thread queues with stealing only if a profile shows the lock hurting.
//
// Jobs must not throw (the engine reports errors as values). A thread that waits keeps running queued jobs instead of
// sleeping, so a job may submit children and wait for them, even with a single worker.
class JobSystem {
public:
    // worker_count 0 means one fewer than the hardware threads (the calling thread helps while it waits), at least 1.
    explicit JobSystem(u32 worker_count = 0);
    ~JobSystem(); // finishes every queued job, then stops the workers

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    u32 worker_count() const { return static_cast<u32>(workers_.size()); }

    // Queues `job`. If `counter` is given it counts the job until it finishes.
    void run(std::function<void()> job, JobCounter* counter = nullptr);

    // Returns once every job submitted with `counter` has finished, running other queued jobs in the meantime.
    void wait(JobCounter& counter);

    // Splits [0, count) into chunks of about `grain` items and calls fn(begin, end) for each, in parallel. Returns
    // when all chunks are done. The calling thread takes part, so this is safe to call from inside a job.
    template <class Fn>
    void parallel_for(u32 count, u32 grain, Fn&& fn) {
        if (count == 0) return;
        grain = std::max(grain, 1u);
        if (count <= grain) {
            fn(0u, count);
            return;
        }
        JobCounter counter;
        for (u32 begin = 0; begin < count; begin += grain) {
            const u32 end = std::min(begin + grain, count);
            run([&fn, begin, end] { fn(begin, end); }, &counter); // fn outlives the jobs: we wait below
        }
        wait(counter);
    }

private:
    struct Job {
        std::function<void()> fn;
        JobCounter* counter = nullptr;
    };

    void worker_loop();
    void execute(Job& job);

    std::mutex mutex_;
    std::condition_variable cv_; // signalled when a job is queued, a counter reaches zero, or the system stops
    std::deque<Job> queue_;
    std::vector<std::thread> workers_;
    bool stopping_ = false;
};

} // namespace brezel
