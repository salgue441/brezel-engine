#pragma once

#include "brezel/core/error.hpp"
#include "brezel/editor/console.hpp"
#include "brezel/world/components.hpp"
#include "brezel/world/scene_io.hpp"
#include "brezel/world/world.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace brezel::editor {

// Everything the editor panels work on: the open scene, what is selected, the console. Panels read and change this and
// hold no state of their own beyond what they need to draw.
class Editor {
public:
    explicit Editor(ComponentRegistry registry) : components(std::move(registry)) {}

    Console console; // first member that logs: installed before anything else can write a line
    World world;
    ComponentRegistry components;
    Entity selected = null_entity;
    std::filesystem::path scene_path = "scene.brezel.json";
    std::string status; // the outcome of the last scene operation, shown in the menu bar

    bool has_selection() const { return selected != null_entity && world.valid(selected); }

    // New entity named "Entity", selected. `parent` may be null_entity.
    Entity create_entity(Entity parent = null_entity);
    // Removes the entity and its children; clears the selection if it was among them.
    void delete_entity(Entity entity);
    // Moves `child` under `parent` (null_entity for the root), keeping where it is in the world.
    bool reparent(Entity child, Entity parent);

    void new_scene();
    Result<void> save_scene();
    Result<void> load_scene();

    // Runs one line typed into the console and logs what it did (echo under the category "term"). Commands: help,
    // clear, new, save [path], load [path], entities, select NAME, delete.
    void run_command(std::string_view line);
};

} // namespace brezel::editor
