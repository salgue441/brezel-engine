#include "brezel/core/error.hpp"

#include <doctest/doctest.h>

namespace {
brezel::Result<int> parse_positive(int value) {
    if (value <= 0) return brezel::fail("not positive");
    return value;
}
} // namespace

TEST_CASE("Result carries a value or an error message") {
    auto ok = parse_positive(5);
    REQUIRE(ok.has_value());
    CHECK(*ok == 5);

    auto bad = parse_positive(-1);
    REQUIRE_FALSE(bad.has_value());
    CHECK(bad.error().message == "not positive");
}
