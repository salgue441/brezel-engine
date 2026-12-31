#include "brezel/core/arena.hpp"

#include <doctest/doctest.h>

#include <cstdint>

using brezel::Arena;

TEST_CASE("arena hands out aligned, non-overlapping memory") {
    Arena arena(1024);
    auto* a = static_cast<char*>(arena.allocate(3, 1));
    auto* b = static_cast<double*>(arena.allocate(sizeof(double), alignof(double)));
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(b) % alignof(double) == 0);
    CHECK(reinterpret_cast<char*>(b) >= a + 3);
}

TEST_CASE("arena honours large alignments") {
    Arena arena(4096);
    arena.allocate(1, 1); // misalign the cursor
    void* p = arena.allocate(64, 64);
    REQUIRE(p != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(p) % 64 == 0);
}

TEST_CASE("arena returns null when full instead of overflowing") {
    Arena arena(16);
    CHECK(arena.allocate(16, 1) != nullptr);
    CHECK(arena.allocate(1, 1) == nullptr);
    CHECK(arena.allocate(~std::size_t{0}, 1) == nullptr); // size that would overflow offset + size
}

TEST_CASE("arena reset and rewind reuse memory") {
    Arena arena(64);
    void* first = arena.allocate(32, 1);
    const auto marker = arena.mark();
    void* second = arena.allocate(16, 1);
    CHECK(second != first);

    arena.rewind(marker);
    CHECK(arena.allocate(16, 1) == second);

    arena.reset();
    CHECK(arena.used() == 0);
    CHECK(arena.allocate(32, 1) == first);
}

TEST_CASE("arena create constructs objects in place") {
    struct Point {
        int x, y;
    };
    Arena arena(64);
    Point* p = arena.create<Point>(3, 4);
    REQUIRE(p != nullptr);
    CHECK(p->x == 3);
    CHECK(p->y == 4);
}

TEST_CASE("moved-from arena is empty and the target keeps the memory") {
    Arena a(64);
    a.allocate(8, 1);
    Arena b(std::move(a));
    CHECK(b.used() == 8);
    CHECK(b.capacity() == 64);
    CHECK(a.capacity() == 0); // NOLINT(bugprone-use-after-move): testing the moved-from state
    CHECK(a.allocate(1, 1) == nullptr);
}
