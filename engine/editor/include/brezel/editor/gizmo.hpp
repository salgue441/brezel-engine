#pragma once

#include "brezel/core/math.hpp"

#include <optional>

// The maths behind the viewport gizmos: rays from the mouse, and how a drag along an axis or around one turns into a new
// world matrix. No drawing and no UI here, so it can be tested on its own.

namespace brezel::editor {

enum class GizmoMode { translate, rotate, scale };

struct Ray {
    vec3 origin{0.0f};
    vec3 direction{0.0f, 0.0f, -1.0f}; // unit length
};

// The ray through a point of the view. `ndc` is in [-1, 1] on both axes with y pointing down (Vulkan's convention, which
// the engine's projection uses). Works with the engine's reverse-Z projection or a standard one.
Ray screen_ray(vec2 ndc, const mat4& view_projection, const vec3& camera_position);

// Distance along the ray to the plane, or nothing if the ray is parallel to it or the plane is behind the ray.
std::optional<float> ray_plane(const Ray& ray, const vec3& point, const vec3& normal);

// Where on the infinite line (`point` + t * `direction`, direction unit length) the ray passes closest: that t. Nothing
// if the ray and the line are parallel.
std::optional<float> closest_on_line(const Ray& ray, const vec3& point, const vec3& direction);

// Signed angle in radians from `from` to `to`, turning about `axis` (right-handed).
float signed_angle(const vec3& axis, const vec3& from, const vec3& to);

// Axis `index` (0 x, 1 y, 2 z) of the gizmo for an entity with this world matrix: the world axes for moving and turning,
// the entity's own axes for scaling, since scale lives in the entity's space.
vec3 gizmo_axis(GizmoMode mode, const mat4& world, int index);

// A drag in progress. Made when the mouse goes down on a handle, fed the ray each frame until it is released.
struct GizmoDrag {
    GizmoMode mode = GizmoMode::translate;
    int axis = 0;
    mat4 start_world{1.0f}; // the entity's world matrix when the drag began
    vec3 origin{0.0f};      // where the gizmo sits (the entity's world position)
    vec3 direction{1.0f, 0.0f, 0.0f};
    float start_parameter = 0.0f; // translate/scale: t along the axis; rotate: unused
    vec3 start_vector{1.0f, 0.0f, 0.0f}; // rotate: from the origin to where the mouse first hit the ring's plane
};

std::optional<GizmoDrag> begin_drag(GizmoMode mode, int axis, const mat4& world, const Ray& ray);

// The entity's new world matrix for the current mouse ray. Nothing if the ray cannot be resolved this frame.
std::optional<mat4> drag_world_matrix(const GizmoDrag& drag, const Ray& ray);

} // namespace brezel::editor
