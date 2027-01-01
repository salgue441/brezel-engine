#pragma once

#include "brezel/core/math.hpp"
#include "brezel/world/components.hpp"
#include "brezel/world/world.hpp"

#include <string>

namespace brezel {

// What an entity draws until the renderer grows proper mesh and material assets (milestone M3): a built-in mesh by
// name ("cube", "plane" or "suzanne") and a colour.
struct MeshRenderer {
    std::string mesh = "cube";
    vec3 colour{0.8f, 0.8f, 0.8f};
};

} // namespace brezel

template <> struct brezel::reflect::Reflect<brezel::MeshRenderer> {
    static constexpr const char* name = "MeshRenderer";
    static void describe(TypeBuilder<brezel::MeshRenderer>& b) {
        b.field("mesh", &brezel::MeshRenderer::mesh).tooltip("cube, plane or suzanne");
        b.field("colour", &brezel::MeshRenderer::colour);
    }
};

namespace brezel {

// The components the editor app can save and load.
ComponentRegistry make_components();

// Fills an empty world with the demo scene: a floor, a cube with a smaller cube parented to it, and Suzanne.
void populate_demo_scene(World& world);

} // namespace brezel
