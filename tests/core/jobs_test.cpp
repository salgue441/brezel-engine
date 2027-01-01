#include "brezel/core/jobs.hpp"

#include <doctest/doctest.h>

#include <atomic>
#include <numeric>
#include <vector>

using namespace brezel;

TEST_CASE("every submitted job runs exactly once") {
    JobSystem jobs(4);
    std::atomic<int> ran{0};
    JobCounter counter;
    for (int i = 0; i < 1000; ++i) jobs.run([&] { ran.fetch_add(1); }, &counter);
    jobs.wait(counter);
    CHECK(ran.load() == 1000);
    CHECK(counter.done());
}

TEST_CASE("wait on a counter with no jobs returns immediately") {
    JobSystem jobs(2);
    JobCounter counter;
    jobs.wait(counter);
    CHECK(counter.done());
}

TEST_CASE("parallel_for visits every index once, for any grain") {
    JobSystem jobs(3);
    for (const u32 grain : {1u, 7u, 64u, 1000u, 5000u}) {
        std::vector<std::atomic<int>> hits(1000);
        jobs.parallel_for(1000, grain, [&](u32 begin, u32 end) {
            for (u32 i = begin; i < end; ++i) hits[i].fetch_add(1);
        });
        for (u32 i = 0; i < 1000; ++i) REQUIRE(hits[i].load() == 1);
    }
}

TEST_CASE("parallel_for with nothing to do does nothing") {
    JobSystem jobs(2);
    bool called = false;
    jobs.parallel_for(0, 16, [&](u32, u32) { called = true; });
    CHECK_FALSE(called);
}

TEST_CASE("parallel_for computes the same sum as a serial loop") {
    JobSystem jobs(4);
    std::vector<u64> values(100000);
    std::iota(values.begin(), values.end(), 1);

    std::atomic<u64> total{0};
    jobs.parallel_for(static_cast<u32>(values.size()), 1024, [&](u32 begin, u32 end) {
        u64 local = 0;
        for (u32 i = begin; i < end; ++i) local += values[i];
        total.fetch_add(local);
    });
    CHECK(total.load() == std::accumulate(values.begin(), values.end(), u64{0}));
}

TEST_CASE("a job can submit children and wait for them, even with one worker") {
    JobSystem jobs(1);
    std::atomic<int> leaves{0};
    JobCounter outer;
    for (int parent = 0; parent < 8; ++parent) {
        jobs.run(
            [&] {
                JobCounter inner;
                for (int child = 0; child < 8; ++child) jobs.run([&] { leaves.fetch_add(1); }, &inner);
                jobs.wait(inner); // the only worker is busy running this job, so waiting must run the children itself
            },
            &outer);
    }
    jobs.wait(outer);
    CHECK(leaves.load() == 64);
}

TEST_CASE("parallel_for can be nested inside a job") {
    JobSystem jobs(2);
    std::atomic<int> total{0};
    JobCounter counter;
    for (int i = 0; i < 4; ++i)
        jobs.run([&] { jobs.parallel_for(100, 10, [&](u32 b, u32 e) { total.fetch_add(static_cast<int>(e - b)); }); },
                 &counter);
    jobs.wait(counter);
    CHECK(total.load() == 400);
}

TEST_CASE("destroying the system finishes queued jobs") {
    std::atomic<int> ran{0};
    {
        JobSystem jobs(2);
        for (int i = 0; i < 200; ++i) jobs.run([&] { ran.fetch_add(1); });
    } // no wait: the destructor must drain the queue
    CHECK(ran.load() == 200);
}

TEST_CASE("worker_count defaults to at least one") {
    JobSystem jobs;
    CHECK(jobs.worker_count() >= 1);
}
