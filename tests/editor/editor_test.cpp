#include "brezel/editor/editor.hpp"

#include <doctest/doctest.h>

#include <filesystem>

using namespace brezel;
using namespace brezel::editor;

TEST_CASE("creating an entity selects it, under the given parent") {
    Editor ed(default_components());
    const Entity parent = ed.create_entity();
    const Entity child = ed.create_entity(parent);
    CHECK(ed.selected == child);
    CHECK(ed.world.parent(child) == parent);
    CHECK(ed.has_selection());
}

TEST_CASE("an invalid parent makes a root entity") {
    Editor ed(default_components());
    const Entity gone = ed.create_entity();
    ed.delete_entity(gone);
    const Entity e = ed.create_entity(gone);
    CHECK(ed.world.valid(e));
    CHECK(ed.world.parent(e) == null_entity);
}

TEST_CASE("deleting clears the selection only when the selection goes too") {
    Editor ed(default_components());
    const Entity a = ed.create_entity();
    const Entity b = ed.create_entity(a);
    const Entity other = ed.create_entity();

    ed.selected = other;
    ed.delete_entity(a);
    CHECK(ed.selected == other); // unrelated: stays
    CHECK_FALSE(ed.world.valid(b));

    ed.delete_entity(other);
    CHECK(ed.selected == null_entity);
    CHECK_FALSE(ed.has_selection());
}

TEST_CASE("deleting a parent clears a selected descendant") {
    Editor ed(default_components());
    const Entity a = ed.create_entity();
    const Entity b = ed.create_entity(a);
    const Entity c = ed.create_entity(b);
    ed.selected = c;
    ed.delete_entity(a);
    CHECK(ed.selected == null_entity);
}

TEST_CASE("deleting an entity that is already gone is harmless") {
    Editor ed(default_components());
    const Entity e = ed.create_entity();
    ed.delete_entity(e);
    ed.delete_entity(e);
    CHECK(ed.world.size() == 0);
}

TEST_CASE("reparenting keeps the entity where it is in the world") {
    Editor ed(default_components());
    const Entity parent = ed.create_entity();
    ed.world.get<Transform>(parent).position = {5.0f, 0.0f, 0.0f};
    const Entity child = ed.create_entity();
    ed.world.get<Transform>(child).position = {1.0f, 2.0f, 3.0f};

    REQUIRE(ed.reparent(child, parent));
    const vec3 world = vec3(ed.world.world_matrix(child)[3]);
    CHECK(world.x == doctest::Approx(1.0f));
    CHECK(world.y == doctest::Approx(2.0f));
    CHECK(world.z == doctest::Approx(3.0f));
    CHECK(ed.world.get<Transform>(child).position.x == doctest::Approx(-4.0f)); // local, relative to the parent

    CHECK_FALSE(ed.reparent(parent, child)); // would loop
}

TEST_CASE("new scene empties the world and the selection") {
    Editor ed(default_components());
    ed.create_entity();
    ed.new_scene();
    CHECK(ed.world.size() == 0);
    CHECK_FALSE(ed.has_selection());
}

TEST_CASE("save and load go through the scene path and report the outcome") {
    const auto dir = std::filesystem::temp_directory_path() / "brezel_editor_test";
    std::filesystem::remove_all(dir);

    Editor ed(default_components());
    ed.scene_path = dir / "level.json";
    const Entity a = ed.create_entity();
    ed.world.get<Name>(a).value = "Lamp";
    ed.world.get<Transform>(a).position = {1.0f, 2.0f, 3.0f};
    REQUIRE(ed.save_scene().has_value());
    CHECK(ed.status.find("Saved") != std::string::npos);

    ed.new_scene();
    REQUIRE(ed.load_scene().has_value());
    CHECK(ed.status.find("Loaded") != std::string::npos);
    REQUIRE(ed.world.roots().size() == 1);
    const Entity loaded = ed.world.roots()[0];
    CHECK(ed.world.get<Name>(loaded).value == "Lamp");
    CHECK(ed.world.get<Transform>(loaded).position == vec3(1.0f, 2.0f, 3.0f));
    CHECK_FALSE(ed.has_selection()); // the old handles are gone after a load

    std::filesystem::remove_all(dir);
}

TEST_CASE("a failed load keeps the scene and says why") {
    Editor ed(default_components());
    ed.scene_path = std::filesystem::temp_directory_path() / "brezel_no_such_scene.json";
    ed.create_entity();
    CHECK_FALSE(ed.load_scene().has_value());
    CHECK(ed.world.size() == 1);
    CHECK_FALSE(ed.status.empty());
}

TEST_CASE("the console keeps log lines and drops the oldest past its capacity") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    {
        Console console(3);
        BREZEL_INFO("t", "one");
        BREZEL_WARN("t", "two");
        BREZEL_ERROR("t", "three");
        BREZEL_INFO("t", "four");
        CHECK(console.size() == 3);

        std::vector<std::string> messages;
        std::vector<LogLevel> levels;
        console.visit([&](const ConsoleLine& line) {
            messages.push_back(line.message);
            levels.push_back(line.level);
        });
        REQUIRE(messages.size() == 3);
        CHECK(messages[0] == "two");
        CHECK(messages[2] == "four");
        CHECK(levels[1] == LogLevel::error);

        const u64 revision = console.revision();
        console.clear();
        CHECK(console.size() == 0);
        CHECK(console.revision() > revision);
    }
    set_log_level(before);
}

namespace {
std::vector<ConsoleLine> lines_of(const Editor& ed) {
    std::vector<ConsoleLine> out;
    ed.console.visit([&](const ConsoleLine& line) { out.push_back(line); });
    return out;
}
} // namespace

TEST_CASE("console lines carry a timestamp that does not go backwards") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    Editor ed(default_components());
    BREZEL_INFO("t", "first");
    BREZEL_INFO("t", "second");
    const auto lines = lines_of(ed);
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].seconds >= 0.0);
    CHECK(lines[1].seconds >= lines[0].seconds);
    set_log_level(before);
}

TEST_CASE("typed commands echo themselves and report what they did") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    Editor ed(default_components());
    const Entity a = ed.create_entity();
    ed.world.get<Name>(a).value = "Lamp";
    ed.create_entity(a);

    ed.run_command("  entities  ");
    const auto lines = lines_of(ed);
    REQUIRE(lines.size() >= 3);
    CHECK(lines[0].category == "term");
    CHECK(lines[0].message == "> entities"); // trimmed
    CHECK(lines.back().message == "2 entities");
    set_log_level(before);
}

TEST_CASE("select and delete commands act on entities by name") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    Editor ed(default_components());
    const Entity a = ed.create_entity();
    ed.world.get<Name>(a).value = "Lamp";
    ed.selected = null_entity;

    ed.run_command("select Lamp");
    CHECK(ed.selected == a);
    ed.run_command("delete");
    CHECK_FALSE(ed.world.valid(a));

    ed.console.clear();
    ed.run_command("select Nobody");
    const auto lines = lines_of(ed);
    REQUIRE_FALSE(lines.empty());
    CHECK(lines.back().level == LogLevel::error);
    set_log_level(before);
}

TEST_CASE("an unknown command is an error that points to help; blank input does nothing") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    Editor ed(default_components());
    ed.run_command("   ");
    CHECK(lines_of(ed).empty());

    ed.run_command("frobnicate now");
    const auto lines = lines_of(ed);
    REQUIRE(lines.size() == 2);
    CHECK(lines[1].level == LogLevel::error);
    CHECK(lines[1].message.find("frobnicate") != std::string::npos);
    CHECK(lines[1].message.find("help") != std::string::npos);
    set_log_level(before);
}

TEST_CASE("the clear and new commands empty the console and the scene") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    Editor ed(default_components());
    ed.create_entity();
    ed.run_command("new");
    CHECK(ed.world.size() == 0);
    ed.run_command("clear");
    CHECK(lines_of(ed).empty());
    set_log_level(before);
}

TEST_CASE("undo and redo step through structural edits") {
    Editor ed(default_components());
    CHECK_FALSE(ed.can_undo());

    ed.create_entity();
    ed.commit_now();
    ed.create_entity();
    ed.commit_now();
    CHECK(ed.world.size() == 2);

    CHECK(ed.undo());
    CHECK(ed.world.size() == 1);
    CHECK(ed.can_redo());
    CHECK(ed.undo());
    CHECK(ed.world.size() == 0);
    CHECK_FALSE(ed.undo());

    CHECK(ed.redo());
    CHECK(ed.redo());
    CHECK(ed.world.size() == 2);
    CHECK_FALSE(ed.redo());
}

TEST_CASE("a burst of edits is one step, and undo restores the selection") {
    Editor ed(default_components());
    const Entity e = ed.create_entity();
    ed.commit_now();

    for (int i = 1; i <= 10; ++i) {
        ed.world.get<Name>(e).value = "Name" + std::to_string(i); // a drag or typing: many changes in a row
        ed.mark_changed();
        ed.tick(0.016, /*pointer_down=*/true); // still held: must not split the step
    }
    ed.tick(0.5, false); // released and settled
    CHECK(ed.undo());
    REQUIRE(ed.has_selection());
    CHECK(ed.world.get<Name>(ed.selected).value == "Entity"); // one undo undid the whole burst
}

TEST_CASE("a new edit clears what could have been redone") {
    Editor ed(default_components());
    ed.create_entity();
    ed.commit_now();
    REQUIRE(ed.undo());
    REQUIRE(ed.can_redo());
    ed.create_entity();
    ed.commit_now();
    CHECK_FALSE(ed.can_redo());
}

TEST_CASE("new scene starts a fresh history") {
    Editor ed(default_components());
    ed.create_entity();
    ed.commit_now();
    ed.new_scene();
    CHECK_FALSE(ed.can_undo());
    CHECK_FALSE(ed.can_redo());
}

TEST_CASE("a console stops receiving lines once it is destroyed") {
    const LogLevel before = log_level();
    set_log_level(LogLevel::info);
    { Console console; }
    BREZEL_INFO("t", "after the console is gone"); // must not touch freed memory
    set_log_level(before);
    CHECK(true);
}
