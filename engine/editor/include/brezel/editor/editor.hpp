#pragma once

#include "brezel/core/error.hpp"
#include "brezel/editor/console.hpp"
#include "brezel/world/components.hpp"
#include "brezel/world/scene_io.hpp"
#include "brezel/world/world.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace brezel::editor {

// Everything the editor panels work on: the open scene, what is selected, the console. Panels read and change this and
// hold no state of their own beyond what they need to draw.
class Editor {
public:
    explicit Editor(ComponentRegistry registry) : components(std::move(registry)) { committed_ = take_snapshot(); }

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

    // Undo and redo, by whole-scene snapshots: scenes at this scale are small, and it makes every kind of edit undoable
    // without writing a command for each. Call mark_changed() after an edit and tick() once a frame; a burst of edits
    // (dragging a slider, typing a name) becomes one undo step when it ends. Structural edits made through this class
    // (create, delete, reparent) mark themselves.
    void mark_changed();
    // `pointer_down`: a mouse button is held, so an edit may still be in progress.
    void tick(double dt_seconds, bool pointer_down);
    void commit_now() { commit(); } // ends the current burst of edits immediately
    bool undo();
    bool redo();
    bool can_undo() const { return !undo_.empty() || dirty_; }
    bool can_redo() const { return !redo_.empty(); }
    // Makes the current scene the starting point: nothing earlier can be undone. Done after new and load.
    void reset_history();

    // Runs one line typed into the console and logs what it did (echo under the category "term"). Commands: help,
    // clear, new, save [path], load [path], entities, select NAME, delete.
    void run_command(std::string_view line);

private:
    struct Snapshot {
        std::string scene;
        i64 selected = -1; // index in save order, -1 for none
    };
    static constexpr usize kMaxUndoSteps = 100;
    static constexpr double kSettleSeconds = 0.35; // quiet time after the last change before it counts as one step

    Snapshot take_snapshot() const;
    void restore(const Snapshot& snapshot);
    void commit(); // the pending changes become an undo step

    Snapshot committed_; // the scene as of the last finished edit
    std::vector<Snapshot> undo_;
    std::vector<Snapshot> redo_;
    bool dirty_ = false;
    double idle_ = 0.0;
};

} // namespace brezel::editor
