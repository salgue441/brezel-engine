#include "brezel/core/math.hpp"

#include <doctest/doctest.h>

using namespace brezel;

namespace {
float ndc_depth(const mat4& projection, float view_z) {
    const vec4 clip = projection * vec4(0.0f, 0.0f, view_z, 1.0f);
    return clip.z / clip.w;
}
} // namespace

TEST_CASE("reverse-Z maps the near plane to 1 and the far plane to 0") {
    const mat4 p = perspective_reverse_z(1.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    CHECK(ndc_depth(p, -0.1f) == doctest::Approx(1.0f));
    CHECK(ndc_depth(p, -100.0f) == doctest::Approx(0.0f).epsilon(1e-4));
}

TEST_CASE("reverse-Z depth decreases with distance") {
    const mat4 p = perspective_reverse_z(1.0f, 1.0f, 0.1f, 100.0f);
    CHECK(ndc_depth(p, -1.0f) > ndc_depth(p, -10.0f));
    CHECK(ndc_depth(p, -10.0f) > ndc_depth(p, -50.0f));
}

TEST_CASE("the projection flips Y for Vulkan clip space") {
    const mat4 p = perspective_reverse_z(1.0f, 1.0f, 0.1f, 100.0f);
    const vec4 above = p * vec4(0.0f, 1.0f, -5.0f, 1.0f); // a point above the view axis
    CHECK(above.y < 0.0f);                                  // lands at negative clip Y, which is the top in Vulkan
}
