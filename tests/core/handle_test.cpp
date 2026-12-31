#include "brezel/core/handle.hpp"

#include <doctest/doctest.h>

namespace {
struct WidgetTag {};
using WidgetHandle = brezel::Handle<WidgetTag>;
} // namespace

TEST_CASE("a default handle is invalid") {
    WidgetHandle h;
    CHECK_FALSE(h.valid());
}

TEST_CASE("handles compare by index and generation") {
    const WidgetHandle a{.index = 1, .generation = 1};
    const WidgetHandle same{.index = 1, .generation = 1};
    const WidgetHandle reused_slot{.index = 1, .generation = 2};
    CHECK(a == same);
    CHECK(a != reused_slot); // a stale handle does not equal the slot's new occupant
    CHECK(a.valid());
}
