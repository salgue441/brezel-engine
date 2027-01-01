#pragma once

#include "brezel/core/math.hpp"

namespace brezel {

class InputState;

// A free-flying camera: WASD moves along the view direction and sideways, Q and E move down and up, Shift is faster,
// and mouse motion turns the view while `look` is true. Yaw 0 looks down -Z; positive yaw turns right.
class FlyCamera {
public:
    vec3 position{0.0f, 1.5f, 5.0f};
    float yaw = 0.0f;   // radians, around +Y
    float pitch = 0.0f; // radians, clamped short of straight up and down
    float speed = 4.0f;            // metres per second
    float fast_multiplier = 3.0f;  // applied while Shift is held
    float look_sensitivity = 0.0025f; // radians per pixel of mouse motion
    float fov = glm::radians(60.0f);

    void update(const InputState& input, float dt, bool look);

    vec3 forward() const;
    vec3 right() const;
    mat4 view() const;
    mat4 projection(float aspect, float near_plane = 0.1f, float far_plane = 200.0f) const;
};

} // namespace brezel
