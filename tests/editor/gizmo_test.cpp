#include "brezel/editor/gizmo.hpp"

#include <doctest/doctest.h>

#include <cmath>

using namespace brezel;
using namespace brezel::editor;

namespace {

constexpr float kTol = 1e-3f;

struct Camera {
    vec3 eye{0.0f, 0.0f, 5.0f};
    mat4 view = glm::lookAt(eye, vec3(0.0f), vec3(0.0f, 1.0f, 0.0f));
    mat4 projection = perspective_reverse_z(glm::radians(60.0f), 1.0f, 0.1f, 200.0f);
    mat4 view_projection() const { return projection * view; }
};

Ray ray_to(const Camera& camera, const vec3& target) {
    return {camera.eye, glm::normalize(target - camera.eye)};
}

} // namespace

TEST_CASE("the ray through the middle of the view looks straight ahead") {
    const Camera camera;
    const Ray ray = screen_ray({0.0f, 0.0f}, camera.view_projection(), camera.eye);
    CHECK(ray.origin == camera.eye);
    CHECK(ray.direction.x == doctest::Approx(0.0f).epsilon(kTol));
    CHECK(ray.direction.y == doctest::Approx(0.0f).epsilon(kTol));
    CHECK(ray.direction.z == doctest::Approx(-1.0f).epsilon(kTol));
}

TEST_CASE("screen rays go through the point that projects to that pixel") {
    const Camera camera;
    const vec3 point(1.0f, -0.5f, 0.0f);
    const vec4 clip = camera.view_projection() * vec4(point, 1.0f);
    const vec2 ndc = vec2(clip) / clip.w;
    const Ray ray = screen_ray(ndc, camera.view_projection(), camera.eye);
    const Ray expected = ray_to(camera, point);
    CHECK(glm::dot(ray.direction, expected.direction) == doctest::Approx(1.0f).epsilon(kTol));
}

TEST_CASE("ray and plane") {
    const Ray ray{{0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    const auto hit = ray_plane(ray, vec3(0.0f), vec3(0.0f, 0.0f, 1.0f));
    REQUIRE(hit);
    CHECK(*hit == doctest::Approx(5.0f));
    CHECK_FALSE(ray_plane(ray, vec3(0.0f), vec3(1.0f, 0.0f, 0.0f)));                 // parallel
    CHECK_FALSE(ray_plane(ray, vec3(0.0f, 0.0f, 10.0f), vec3(0.0f, 0.0f, 1.0f)));    // behind
}

TEST_CASE("closest point on a line") {
    // A ray passing over the x axis at x = 2.
    const Ray ray{{2.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
    const auto t = closest_on_line(ray, vec3(0.0f), vec3(1.0f, 0.0f, 0.0f));
    REQUIRE(t);
    CHECK(*t == doctest::Approx(2.0f));
    CHECK_FALSE(closest_on_line({{0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}}, vec3(0.0f), vec3(1.0f, 0.0f, 0.0f))); // parallel
}

TEST_CASE("signed angle follows the right-hand rule") {
    CHECK(signed_angle({0, 0, 1}, {1, 0, 0}, {0, 1, 0}) == doctest::Approx(glm::half_pi<float>()));
    CHECK(signed_angle({0, 0, 1}, {0, 1, 0}, {1, 0, 0}) == doctest::Approx(-glm::half_pi<float>()));
}

TEST_CASE("dragging the x handle moves the entity along x only") {
    const Camera camera;
    const mat4 start = glm::translate(mat4(1.0f), vec3(0.0f, 0.5f, 0.0f));
    const auto drag = begin_drag(GizmoMode::translate, 0, start, ray_to(camera, vec3(0.0f, 0.5f, 0.0f)));
    REQUIRE(drag);
    const auto moved = drag_world_matrix(*drag, ray_to(camera, vec3(1.5f, 0.5f, 0.0f)));
    REQUIRE(moved);
    CHECK((*moved)[3].x == doctest::Approx(1.5f).epsilon(kTol));
    CHECK((*moved)[3].y == doctest::Approx(0.5f).epsilon(kTol));
    CHECK((*moved)[3].z == doctest::Approx(0.0f).epsilon(kTol));
}

TEST_CASE("dragging a translate handle by a little does not jump to the mouse") {
    // Grab the arrow away from the entity's centre: the entity keeps its offset from the cursor.
    const Camera camera;
    const mat4 start(1.0f);
    const auto drag = begin_drag(GizmoMode::translate, 0, start, ray_to(camera, vec3(1.0f, 0.0f, 0.0f)));
    REQUIRE(drag);
    const auto moved = drag_world_matrix(*drag, ray_to(camera, vec3(1.0f, 0.0f, 0.0f)));
    REQUIRE(moved);
    CHECK((*moved)[3].x == doctest::Approx(0.0f).epsilon(kTol));
}

TEST_CASE("dragging the scale handle scales by the ratio of the distances") {
    const Camera camera;
    const mat4 start = glm::scale(mat4(1.0f), vec3(2.0f));
    const auto drag = begin_drag(GizmoMode::scale, 1, start, ray_to(camera, vec3(0.0f, 1.0f, 0.0f)));
    REQUIRE(drag);
    const auto scaled = drag_world_matrix(*drag, ray_to(camera, vec3(0.0f, 2.0f, 0.0f)));
    REQUIRE(scaled);
    CHECK(glm::length(vec3((*scaled)[0])) == doctest::Approx(2.0f).epsilon(kTol)); // x untouched
    CHECK(glm::length(vec3((*scaled)[1])) == doctest::Approx(4.0f).epsilon(kTol)); // y doubled
    CHECK(glm::length(vec3((*scaled)[2])) == doctest::Approx(2.0f).epsilon(kTol));
}

TEST_CASE("scaling cannot collapse or flip an axis") {
    const Camera camera;
    const auto drag = begin_drag(GizmoMode::scale, 0, mat4(1.0f), ray_to(camera, vec3(1.0f, 0.0f, 0.0f)));
    REQUIRE(drag);
    const auto scaled = drag_world_matrix(*drag, ray_to(camera, vec3(-3.0f, 0.0f, 0.0f)));
    REQUIRE(scaled);
    CHECK(glm::length(vec3((*scaled)[0])) > 0.0f);
    CHECK((*scaled)[0].x > 0.0f);
}

TEST_CASE("dragging the z ring turns the entity about z around its own position") {
    const Camera camera;
    const mat4 start = glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f));
    const auto drag = begin_drag(GizmoMode::rotate, 2, start, ray_to(camera, vec3(2.0f, 0.0f, 0.0f)));
    REQUIRE(drag);
    const auto turned = drag_world_matrix(*drag, ray_to(camera, vec3(1.0f, 1.0f, 0.0f))); // a quarter turn, counter-clockwise
    REQUIRE(turned);
    CHECK((*turned)[3].x == doctest::Approx(1.0f).epsilon(kTol)); // position unchanged
    const vec3 x_axis = vec3((*turned)[0]);
    CHECK(std::fabs(x_axis.x) < kTol);
    CHECK(x_axis.y == doctest::Approx(1.0f).epsilon(kTol)); // the local x now points up
}

TEST_CASE("scale handles follow the entity's own axes, the others the world's") {
    const mat4 turned = glm::rotate(mat4(1.0f), glm::half_pi<float>(), vec3(0.0f, 0.0f, 1.0f));
    const vec3 local = gizmo_axis(GizmoMode::scale, turned, 0);
    CHECK(local.y == doctest::Approx(1.0f).epsilon(kTol));
    const vec3 global = gizmo_axis(GizmoMode::translate, turned, 0);
    CHECK(global.x == doctest::Approx(1.0f));
}
