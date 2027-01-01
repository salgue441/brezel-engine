#include "brezel/editor/gizmo.hpp"

#include <algorithm>
#include <cmath>

namespace brezel::editor {

namespace {
constexpr float kMinScale = 0.01f; // a gizmo drag never flips or collapses an axis
}

Ray screen_ray(vec2 ndc, const mat4& view_projection, const vec3& camera_position) {
    // Any depth strictly between the planes lies on the ray; 0.5 is safe for both depth conventions.
    const vec4 clip(ndc.x, ndc.y, 0.5f, 1.0f);
    const vec4 world = glm::inverse(view_projection) * clip;
    const vec3 point = vec3(world) / world.w;
    return {camera_position, glm::normalize(point - camera_position)};
}

std::optional<float> ray_plane(const Ray& ray, const vec3& point, const vec3& normal) {
    const float denominator = glm::dot(normal, ray.direction);
    if (std::fabs(denominator) < 1e-6f) return std::nullopt;
    const float t = glm::dot(point - ray.origin, normal) / denominator;
    if (t < 0.0f) return std::nullopt;
    return t;
}

std::optional<float> closest_on_line(const Ray& ray, const vec3& point, const vec3& direction) {
    // Closest points between two lines: solve for the parameter on the second line.
    const vec3 w = ray.origin - point;
    const float b = glm::dot(ray.direction, direction);
    const float d = glm::dot(ray.direction, w);
    const float e = glm::dot(direction, w);
    const float denominator = 1.0f - b * b; // both unit length
    if (denominator < 1e-6f) return std::nullopt;
    return (e - b * d) / denominator;
}

float signed_angle(const vec3& axis, const vec3& from, const vec3& to) {
    return std::atan2(glm::dot(axis, glm::cross(from, to)), glm::dot(from, to));
}

vec3 gizmo_axis(GizmoMode mode, const mat4& world, int index) {
    if (mode == GizmoMode::scale) {
        const vec3 column = vec3(world[index]);
        const float length = glm::length(column);
        if (length > 1e-8f) return column / length;
    }
    vec3 axis(0.0f);
    axis[index] = 1.0f;
    return axis;
}

std::optional<GizmoDrag> begin_drag(GizmoMode mode, int axis, const mat4& world, const Ray& ray) {
    GizmoDrag drag;
    drag.mode = mode;
    drag.axis = axis;
    drag.start_world = world;
    drag.origin = vec3(world[3]);
    drag.direction = gizmo_axis(mode, world, axis);

    if (mode == GizmoMode::rotate) {
        const auto t = ray_plane(ray, drag.origin, drag.direction);
        if (!t) return std::nullopt;
        const vec3 arm = ray.origin + ray.direction * *t - drag.origin;
        if (glm::length(arm) < 1e-5f) return std::nullopt;
        drag.start_vector = glm::normalize(arm);
    } else {
        const auto t = closest_on_line(ray, drag.origin, drag.direction);
        if (!t) return std::nullopt;
        drag.start_parameter = *t;
        if (mode == GizmoMode::scale && std::fabs(*t) < 1e-4f) return std::nullopt; // grabbed at the centre: no ratio
    }
    return drag;
}

std::optional<mat4> drag_world_matrix(const GizmoDrag& drag, const Ray& ray) {
    switch (drag.mode) {
    case GizmoMode::translate: {
        const auto t = closest_on_line(ray, drag.origin, drag.direction);
        if (!t) return std::nullopt;
        return glm::translate(mat4(1.0f), drag.direction * (*t - drag.start_parameter)) * drag.start_world;
    }
    case GizmoMode::scale: {
        const auto t = closest_on_line(ray, drag.origin, drag.direction);
        if (!t) return std::nullopt;
        vec3 factors(1.0f);
        factors[drag.axis] = std::max(*t / drag.start_parameter, kMinScale);
        return drag.start_world * glm::scale(mat4(1.0f), factors);
    }
    case GizmoMode::rotate: {
        const auto t = ray_plane(ray, drag.origin, drag.direction);
        if (!t) return std::nullopt;
        const vec3 arm = ray.origin + ray.direction * *t - drag.origin;
        if (glm::length(arm) < 1e-5f) return std::nullopt;
        const float angle = signed_angle(drag.direction, drag.start_vector, glm::normalize(arm));
        const mat4 turn = glm::translate(mat4(1.0f), drag.origin) * glm::rotate(mat4(1.0f), angle, drag.direction) *
                          glm::translate(mat4(1.0f), -drag.origin);
        return turn * drag.start_world;
    }
    }
    return std::nullopt;
}

} // namespace brezel::editor
