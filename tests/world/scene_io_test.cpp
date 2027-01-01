#include "brezel/world/scene_io.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

using namespace brezel;

namespace {

struct Light {
    vec3 colour{1.0f};
    float intensity = 1.0f;
};

} // namespace

BREZEL_REFLECT(Light, colour, intensity)

namespace {

ComponentRegistry registry_with_light() {
    ComponentRegistry r = default_components();
    r.add<Light>();
    return r;
}

// a root with two children, one of which has a child, plus a second root; the first child has a light
World sample_world() {
    World w;
    const Entity root = w.create("root");
    const Entity a = w.create("a", root);
    w.create("b", root);
    w.create("a1", a);
    w.create("other");
    w.get<Transform>(a).position = {1.0f, 2.0f, 3.0f};
    w.get<Transform>(a).rotation = glm::angleAxis(glm::radians(40.0f), vec3(0.0f, 1.0f, 0.0f));
    w.add<Light>(a, Light{{0.1f, 0.2f, 0.3f}, 8.0f});
    return w;
}

Entity find_named(const World& w, const std::string& name) {
    for (const Entity e : w.registry().view<Name>())
        if (w.get<Name>(e).value == name) return e;
    return null_entity;
}

std::string minimal(const std::string& entities) {
    return R"({"format": "brezel-scene", "version": 1, "entities": )" + entities + "}";
}

} // namespace

TEST_CASE("a scene round trips with hierarchy, order, transforms and components") {
    const auto reg = registry_with_light();
    const World original = sample_world();
    const std::string text = save_world(original, reg);

    World loaded;
    REQUIRE(load_world(loaded, text, reg).has_value());
    CHECK(loaded.size() == 5);

    REQUIRE(loaded.roots().size() == 2);
    CHECK(loaded.get<Name>(loaded.roots()[0]).value == "root");
    CHECK(loaded.get<Name>(loaded.roots()[1]).value == "other");

    const Entity root = loaded.roots()[0];
    REQUIRE(loaded.children(root).size() == 2);
    const Entity a = loaded.children(root)[0];
    CHECK(loaded.get<Name>(a).value == "a");
    CHECK(loaded.get<Name>(loaded.children(root)[1]).value == "b");
    REQUIRE(loaded.children(a).size() == 1);
    CHECK(loaded.get<Name>(loaded.children(a)[0]).value == "a1");

    CHECK(loaded.get<Transform>(a).position == vec3(1.0f, 2.0f, 3.0f));
    CHECK(loaded.get<Transform>(a).rotation == original.get<Transform>(find_named(original, "a")).rotation);
    REQUIRE(loaded.has<Light>(a));
    CHECK(loaded.get<Light>(a).intensity == 8.0f);
    CHECK(loaded.get<Light>(a).colour == vec3(0.1f, 0.2f, 0.3f));
    CHECK_FALSE(loaded.has<Light>(root));
}

TEST_CASE("saving twice gives the same text") {
    const auto reg = registry_with_light();
    const World w = sample_world();
    World again;
    REQUIRE(load_world(again, save_world(w, reg), reg).has_value());
    CHECK(save_world(w, reg) == save_world(again, reg));
}

TEST_CASE("an empty world round trips") {
    const auto reg = default_components();
    World w;
    World loaded;
    loaded.create("will be replaced");
    REQUIRE(load_world(loaded, save_world(w, reg), reg).has_value());
    CHECK(loaded.size() == 0);
    CHECK(loaded.roots().empty());
}

TEST_CASE("loading replaces the existing contents") {
    const auto reg = registry_with_light();
    World w;
    w.create("old");
    REQUIRE(load_world(w, save_world(sample_world(), reg), reg).has_value());
    CHECK(find_named(w, "old") == null_entity);
    CHECK(w.size() == 5);
}

TEST_CASE("unknown components are skipped, not an error") {
    const auto reg = default_components();
    World w;
    const auto r = load_world(w, minimal(R"([{"name": "x", "components": {"Warp": {"speed": 9}}}])"), reg);
    REQUIRE(r.has_value());
    CHECK(w.size() == 1);
}

TEST_CASE("a missing name and missing components use defaults") {
    const auto reg = default_components();
    World w;
    REQUIRE(load_world(w, minimal(R"([{}])"), reg).has_value());
    REQUIRE(w.size() == 1);
    CHECK(w.get<Name>(w.roots()[0]).value == "Entity");
}

TEST_CASE("parents may be listed after their children") {
    const auto reg = default_components();
    World w;
    REQUIRE(load_world(w, minimal(R"([{"name": "child", "parent": 1}, {"name": "parent"}])"), reg).has_value());
    REQUIRE(w.roots().size() == 1);
    CHECK(w.get<Name>(w.roots()[0]).value == "parent");
    CHECK(w.get<Name>(w.children(w.roots()[0])[0]).value == "child");
}

TEST_CASE("bad input is an error and leaves the world untouched") {
    const auto reg = default_components();
    const std::vector<std::pair<std::string, std::string>> bad = {
        {"not json", "{ nope"},
        {"not an object", "[1, 2]"},
        {"wrong format", R"({"format": "other", "version": 1, "entities": []})"},
        {"no version", R"({"format": "brezel-scene", "entities": []})"},
        {"newer version", R"({"format": "brezel-scene", "version": 99, "entities": []})"},
        {"no entities", R"({"format": "brezel-scene", "version": 1})"},
        {"entity not an object", minimal("[5]")},
        {"name not a string", minimal(R"([{"name": 3}])")},
        {"parent out of range", minimal(R"([{"parent": 4}])")},
        {"parent is negative", minimal(R"([{"parent": -1}])")},
        {"parent is itself", minimal(R"([{"parent": 0}])")},
        {"parent loop", minimal(R"([{"parent": 1}, {"parent": 0}])")},
        {"bad component value", minimal(R"([{"components": {"Transform": {"position": [1, "x", 3]}}}])")},
    };
    for (const auto& [label, text] : bad) {
        CAPTURE(label);
        World w;
        w.create("keep me");
        const auto r = load_world(w, text, reg);
        CHECK_FALSE(r.has_value());
        REQUIRE(w.size() == 1);
        CHECK(w.get<Name>(w.roots()[0]).value == "keep me");
    }
}

TEST_CASE("errors name where the problem is") {
    const auto reg = default_components();
    World w;
    const auto r = load_world(w, minimal(R"([{}, {"components": {"Transform": {"scale": [1, 1]}}}])"), reg);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().message.find("entities[1].components.Transform") != std::string::npos);
}

TEST_CASE("scenes save to and load from a file") {
    const auto reg = registry_with_light();
    const auto dir = std::filesystem::temp_directory_path() / "brezel_scene_io_test";
    std::filesystem::remove_all(dir);
    const auto path = dir / "nested" / "level.scene.json"; // the folders do not exist yet

    REQUIRE(save_world_file(sample_world(), path, reg).has_value());
    CHECK(std::filesystem::exists(path));
    CHECK_FALSE(std::filesystem::exists(path.string() + ".tmp"));

    World loaded;
    REQUIRE(load_world_file(loaded, path, reg).has_value());
    CHECK(loaded.size() == 5);

    // saving again over an existing file works
    REQUIRE(save_world_file(loaded, path, reg).has_value());

    CHECK_FALSE(load_world_file(loaded, dir / "missing.json", reg).has_value());
    std::filesystem::remove_all(dir);
}
