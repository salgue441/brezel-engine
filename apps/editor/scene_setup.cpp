#include "scene_setup.hpp"

namespace brezel {

ComponentRegistry make_components() {
    ComponentRegistry registry = default_components();
    registry.add<MeshRenderer>();
    return registry;
}

void populate_demo_scene(World& world) {
    auto make = [&](const char* name, const char* mesh, vec3 colour, vec3 position, float scale, Entity parent = null_entity) {
        const Entity e = world.create(name, parent);
        world.get<Transform>(e).position = position;
        world.get<Transform>(e).scale = vec3(scale);
        world.add<MeshRenderer>(e, MeshRenderer{mesh, colour});
        return e;
    };

    make("Ground", "plane", {0.16f, 0.2f, 0.3f}, {0.0f, 0.0f, 0.0f}, 1.0f);
    const Entity cube = make("Cube", "cube", {0.9f, 0.55f, 0.2f}, {1.1f, 0.35f, 0.5f}, 0.7f);
    make("Small cube", "cube", {0.35f, 0.75f, 0.55f}, {0.0f, 1.3f, 0.0f}, 0.5f, cube);
    make("Suzanne", "suzanne", {0.85f, 0.75f, 0.65f}, {0.0f, 0.85f, 0.0f}, 0.65f);
}

} // namespace brezel
