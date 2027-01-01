#include "brezel/editor/editor.hpp"

#include "brezel/core/log.hpp"

#include <format>

namespace brezel::editor {

Entity Editor::create_entity(Entity parent) {
    if (parent != null_entity && !world.valid(parent)) parent = null_entity;
    selected = world.create("Entity", parent);
    mark_changed();
    return selected;
}

void Editor::delete_entity(Entity entity) {
    if (!world.valid(entity)) return;
    if (selected != null_entity && (selected == entity || world.is_ancestor(entity, selected))) selected = null_entity;
    world.destroy(entity);
    mark_changed();
}

bool Editor::reparent(Entity child, Entity parent) {
    const bool moved = world.set_parent(child, parent, /*keep_world=*/true);
    if (moved) mark_changed();
    return moved;
}

Editor::Snapshot Editor::take_snapshot() const {
    Snapshot snapshot;
    snapshot.scene = save_world(world, components, 0);
    if (has_selection()) {
        const auto order = save_order(world);
        for (usize i = 0; i < order.size(); ++i)
            if (order[i] == selected) snapshot.selected = static_cast<i64>(i);
    }
    return snapshot;
}

void Editor::restore(const Snapshot& snapshot) {
    if (!load_world(world, snapshot.scene, components)) return; // a snapshot we wrote ourselves; keep the scene if not
    selected = null_entity;
    if (snapshot.selected >= 0) {
        const auto order = save_order(world);
        if (static_cast<usize>(snapshot.selected) < order.size()) selected = order[static_cast<usize>(snapshot.selected)];
    }
}

void Editor::mark_changed() {
    dirty_ = true;
    idle_ = 0.0;
}

void Editor::commit() {
    if (!dirty_) return;
    dirty_ = false;
    idle_ = 0.0;
    Snapshot now = take_snapshot();
    if (now.scene == committed_.scene) return; // edited and put back: nothing to undo
    undo_.push_back(std::move(committed_));
    if (undo_.size() > kMaxUndoSteps) undo_.erase(undo_.begin());
    committed_ = std::move(now);
    redo_.clear();
}

void Editor::tick(double dt_seconds, bool pointer_down) {
    if (!dirty_) return;
    if (pointer_down) {
        idle_ = 0.0; // a drag is still going
        return;
    }
    idle_ += dt_seconds;
    if (idle_ >= kSettleSeconds) commit();
}

bool Editor::undo() {
    commit(); // edits that have not settled yet are the step being undone
    if (undo_.empty()) return false;
    redo_.push_back(std::move(committed_));
    committed_ = std::move(undo_.back());
    undo_.pop_back();
    restore(committed_);
    return true;
}

bool Editor::redo() {
    commit();
    if (redo_.empty()) return false;
    undo_.push_back(std::move(committed_));
    committed_ = std::move(redo_.back());
    redo_.pop_back();
    restore(committed_);
    return true;
}

void Editor::reset_history() {
    undo_.clear();
    redo_.clear();
    dirty_ = false;
    idle_ = 0.0;
    committed_ = take_snapshot();
}

void Editor::new_scene() {
    world = World();
    selected = null_entity;
    status = "New scene";
    reset_history();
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
    if (result) {
        selected = null_entity; // the old entity handles are gone
        reset_history();
    }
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
