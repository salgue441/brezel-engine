#include "brezel/scene/fly_camera.hpp"

#include "brezel/platform/input.hpp"

#include <algorithm>
#include <cmath>

namespace brezel {

namespace {
constexpr float kMaxPitch = glm::radians(89.0f);
constexpr vec3 kUp{0.0f, 1.0f, 0.0f};
} // namespace

vec3 FlyCamera::forward() const {
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}

vec3 FlyCamera::right() const { return glm::normalize(glm::cross(forward(), kUp)); }

void FlyCamera::update(const InputState& input, float dt, bool look) {
    if (look) {
        yaw += input.mouse_dx() * look_sensitivity;
        pitch = std::clamp(pitch - input.mouse_dy() * look_sensitivity, -kMaxPitch, kMaxPitch);
    }

    vec3 move{0.0f};
    if (input.down(Key::W)) move += forward();
    if (input.down(Key::S)) move -= forward();
    if (input.down(Key::D)) move += right();
    if (input.down(Key::A)) move -= right();
    if (input.down(Key::E)) move += kUp;
    if (input.down(Key::Q)) move -= kUp;

    if (glm::dot(move, move) > 0.0f) {
        const bool fast = input.down(Key::LeftShift) || input.down(Key::RightShift);
        position += glm::normalize(move) * (speed * (fast ? fast_multiplier : 1.0f) * dt);
    }
}

mat4 FlyCamera::view() const { return glm::lookAt(position, position + forward(), kUp); }

mat4 FlyCamera::projection(float aspect, float near_plane, float far_plane) const {
    return perspective_reverse_z(fov, aspect, near_plane, far_plane);
}

} // namespace brezel
