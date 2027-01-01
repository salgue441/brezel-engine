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

void Editor::run_command(std::string_view line) {
    const auto first = line.find_first_not_of(" \t");
    if (first == std::string_view::npos) return;
    line = line.substr(first, line.find_last_not_of(" \t") - first + 1);
    BREZEL_INFO("term", "> {}", line);

    const auto space = line.find_first_of(" \t");
    const std::string_view command = line.substr(0, space);
    std::string_view argument;
    if (space != std::string_view::npos) {
        argument = line.substr(space);
        argument = argument.substr(argument.find_first_not_of(" \t"));
    }

    if (command == "help") {
        BREZEL_INFO("cmd", "help               this list");
        BREZEL_INFO("cmd", "clear              empty the console");
        BREZEL_INFO("cmd", "new                start an empty scene");
        BREZEL_INFO("cmd", "save [path]        save the scene (to the current path if none is given)");
        BREZEL_INFO("cmd", "load [path]        load a scene");
        BREZEL_INFO("cmd", "entities           list the entities");
        BREZEL_INFO("cmd", "select NAME        select the entity with that name");
        BREZEL_INFO("cmd", "delete             delete the selected entity");
    } else if (command == "clear") {
        console.clear();
    } else if (command == "new") {
        new_scene();
        BREZEL_INFO("cmd", "empty scene");
    } else if (command == "save" || command == "load") {
        if (!argument.empty()) scene_path = std::string(argument);
        if (command == "save") (void)save_scene();
        else (void)load_scene();
    } else if (command == "entities") {
        usize count = 0;
        const auto print = [&](auto&& self, Entity e, int depth) -> void {
            ++count;
            BREZEL_INFO("cmd", "{:{}}{}", "", depth * 2, world.get<Name>(e).value);
            for (const Entity child : world.children(e)) self(self, child, depth + 1);
        };
        for (const Entity root : world.roots()) print(print, root, 0);
        BREZEL_INFO("cmd", "{} entities", count);
    } else if (command == "select") {
        Entity found = null_entity;
        for (const Entity e : world.registry().view<Name>())
            if (world.get<Name>(e).value == argument) found = e;
        if (found == null_entity) BREZEL_ERROR("cmd", "no entity named '{}'", argument);
        else selected = found;
    } else if (command == "delete") {
        if (has_selection()) delete_entity(selected);
        else BREZEL_ERROR("cmd", "nothing is selected");
    } else {
        BREZEL_ERROR("cmd", "unknown command '{}' (try 'help')", command);
    }
}

} // namespace brezel::editor
