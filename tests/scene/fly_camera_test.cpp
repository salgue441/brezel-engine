#include "brezel/platform/input.hpp"
#include "brezel/scene/fly_camera.hpp"

#include <doctest/doctest.h>

#include <cmath>

using namespace brezel;

namespace {
constexpr float kEps = 1e-4f;

void check_near(const vec3& a, const vec3& b) {
    CHECK(a.x == doctest::Approx(b.x).epsilon(kEps));
    CHECK(a.y == doctest::Approx(b.y).epsilon(kEps));
    CHECK(a.z == doctest::Approx(b.z).epsilon(kEps));
}
} // namespace

TEST_CASE("a camera with zero yaw and pitch looks down -Z") {
    FlyCamera camera;
    check_near(camera.forward(), {0.0f, 0.0f, -1.0f});
    check_near(camera.right(), {1.0f, 0.0f, 0.0f});
}

TEST_CASE("positive yaw turns the camera to the right") {
    FlyCamera camera;
    camera.yaw = glm::radians(90.0f);
    check_near(camera.forward(), {1.0f, 0.0f, 0.0f});
}

TEST_CASE("W moves along the view direction at the configured speed") {
    FlyCamera camera;
    camera.position = vec3(0.0f);
    camera.speed = 2.0f;
    InputState input;
    input.on_key_down(Key::W, false);
    camera.update(input, 0.5f, false);
    check_near(camera.position, {0.0f, 0.0f, -1.0f});
}

TEST_CASE("diagonal movement is not faster than straight movement") {
    FlyCamera camera;
    camera.position = vec3(0.0f);
    camera.speed = 1.0f;
    InputState input;
    input.on_key_down(Key::W, false);
    input.on_key_down(Key::D, false);
    camera.update(input, 1.0f, false);
    CHECK(glm::length(camera.position) == doctest::Approx(1.0f).epsilon(kEps));
}

TEST_CASE("shift multiplies the speed") {
    FlyCamera camera;
    camera.position = vec3(0.0f);
    camera.speed = 1.0f;
    camera.fast_multiplier = 3.0f;
    InputState input;
    input.on_key_down(Key::E, false);
    input.on_key_down(Key::LeftShift, false);
    camera.update(input, 1.0f, false);
    check_near(camera.position, {0.0f, 3.0f, 0.0f});
}

TEST_CASE("mouse motion only turns the camera while look is on") {
    FlyCamera camera;
    InputState input;
    input.on_mouse_move(0.0f, 0.0f, 100.0f, 0.0f);

    camera.update(input, 0.016f, false);
    CHECK(camera.yaw == 0.0f);

    camera.update(input, 0.016f, true);
    CHECK(camera.yaw == doctest::Approx(100.0f * camera.look_sensitivity));
}

TEST_CASE("pitch stops short of straight up and down") {
    FlyCamera camera;
    InputState input;
    input.on_mouse_move(0.0f, 0.0f, 0.0f, -1.0e6f); // far up
    camera.update(input, 0.016f, true);
    CHECK(camera.pitch < glm::radians(90.0f));
    CHECK(camera.pitch > glm::radians(88.0f));
    CHECK(std::isfinite(camera.right().x)); // the basis stays well defined at the limit
}
