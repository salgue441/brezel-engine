#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace brezel {

using glm::mat3;
using glm::mat4;
using glm::vec2;
using glm::vec3;
using glm::vec4;

// Conventions: right-handed world, +Y up, the camera looks down -Z, angles in radians.

// Perspective projection for Vulkan with reversed depth: the near plane maps to depth 1 and the far plane to 0, which
// spreads floating point precision evenly over the view range. Pair it with a depth clear of 0 and a GREATER compare.
// The Y axis is flipped because Vulkan's clip space points down.
inline mat4 perspective_reverse_z(float fovy, float aspect, float near_plane, float far_plane) {
    mat4 m = glm::perspectiveRH_ZO(fovy, aspect, far_plane, near_plane); // swapped planes give the reversed mapping
    m[1][1] *= -1.0f;
    return m;
}

} // namespace brezel
