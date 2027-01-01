#include "brezel/editor/editor.hpp"

#include "brezel/core/log.hpp"

#include <format>

namespace brezel::editor {

Entity Editor::create_entity(Entity parent) {
    if (parent != null_entity && !world.valid(parent)) parent = null_entity;
    selected = world.create("Entity", parent);
    return selected;
}

void Editor::delete_entity(Entity entity) {
    if (!world.valid(entity)) return;
    if (selected != null_entity && (selected == entity || world.is_ancestor(entity, selected))) selected = null_entity;
    world.destroy(entity);
}

bool Editor::reparent(Entity child, Entity parent) { return world.set_parent(child, parent, /*keep_world=*/true); }

void Editor::new_scene() {
    world = World();
    selected = null_entity;
    status = "New scene";
}

Result<void> Editor::save_scene() {
    auto result = save_world_file(world, scene_path, components);
    status = result ? std::format("Saved {}", scene_path.string()) : result.error().message;
    if (result) BREZEL_INFO("editor", "saved {}", scene_path.string());
    else BREZEL_ERROR("editor", "{}", result.error().message);
    return result;
}

Result<void> Editor::load_scene() {
    auto result = load_world_file(world, scene_path, components);
    if (result) selected = null_entity; // the old entity handles are gone
    status = result ? std::format("Loaded {}", scene_path.string()) : result.error().message;
    if (result) BREZEL_INFO("editor", "loaded {}", scene_path.string());
    else BREZEL_ERROR("editor", "{}", result.error().message);
    return result;
}

} // namespace brezel::editor
