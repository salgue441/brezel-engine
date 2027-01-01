#include "brezel/world/world.hpp"

#include <doctest/doctest.h>

#include <algorithm>

using namespace brezel;

namespace {
bool has_child(const World& w, Entity parent, Entity child) {
    const auto kids = w.children(parent);
    return std::find(kids.begin(), kids.end(), child) != kids.end();
}
} // namespace

TEST_CASE("a new entity has a name, an identity transform and no parent") {
    World w;
    const Entity e = w.create("Cube");
    CHECK(w.valid(e));
    CHECK(w.get<Name>(e).value == "Cube");
    CHECK(w.get<Transform>(e).position == vec3(0.0f));
    CHECK(w.parent(e) == null_entity);
    CHECK(w.children(e).empty());
}

TEST_CASE("creating under a parent links both sides, in order") {
    World w;
    const Entity root = w.create("root");
    const Entity a = w.create("a", root);
    const Entity b = w.create("b", root);
    CHECK(w.parent(a) == root);
    REQUIRE(w.children(root).size() == 2);
    CHECK(w.children(root)[0] == a);
    CHECK(w.children(root)[1] == b);
}

TEST_CASE("roots lists only parentless entities") {
    World w;
    const Entity r1 = w.create("r1");
    w.create("child", r1);
    const Entity r2 = w.create("r2");
    const auto roots = w.roots();
    REQUIRE(roots.size() == 2);
    CHECK(roots[0] == r1);
    CHECK(roots[1] == r2);
}

TEST_CASE("roots keep their order after destroys and reparenting") {
    World w;
    const Entity a = w.create("a");
    const Entity b = w.create("b");
    const Entity c = w.create("c");
    const Entity d = w.create("d");
    w.destroy(b);
    REQUIRE(w.roots().size() == 3);
    CHECK(w.roots()[0] == a);
    CHECK(w.roots()[1] == c);
    CHECK(w.roots()[2] == d);

    REQUIRE(w.set_parent(c, a));
    REQUIRE(w.set_parent(c, null_entity)); // back to root: goes last
    REQUIRE(w.roots().size() == 3);
    CHECK(w.roots()[0] == a);
    CHECK(w.roots()[1] == d);
    CHECK(w.roots()[2] == c);
    CHECK(w.size() == 3);
}

TEST_CASE("keep_world reparenting leaves the world position unchanged") {
    World w;
    const Entity parent = w.create("parent");
    w.get<Transform>(parent).position = {10.0f, 0.0f, 0.0f};
    w.get<Transform>(parent).scale = vec3(2.0f);
    w.get<Transform>(parent).rotation = glm::angleAxis(glm::radians(30.0f), vec3(0.0f, 1.0f, 0.0f));
    const Entity child = w.create("child");
    w.get<Transform>(child).position = {3.0f, 1.0f, -2.0f};
    w.get<Transform>(child).rotation = glm::angleAxis(glm::radians(50.0f), vec3(1.0f, 0.0f, 0.0f));

    const mat4 before = w.world_matrix(child);
    REQUIRE(w.set_parent(child, parent, true));
    const mat4 after = w.world_matrix(child);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) CHECK(after[c][r] == doctest::Approx(before[c][r]).epsilon(1e-4));

    // and back to the root
    REQUIRE(w.set_parent(child, null_entity, true));
    const mat4 again = w.world_matrix(child);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) CHECK(again[c][r] == doctest::Approx(before[c][r]).epsilon(1e-4));
}

TEST_CASE("without keep_world the local transform is kept") {
    World w;
    const Entity parent = w.create("parent");
    w.get<Transform>(parent).position = {10.0f, 0.0f, 0.0f};
    const Entity child = w.create("child");
    w.get<Transform>(child).position = {1.0f, 0.0f, 0.0f};
    REQUIRE(w.set_parent(child, parent));
    CHECK(w.get<Transform>(child).position == vec3(1.0f, 0.0f, 0.0f));
    CHECK(w.world_matrix(child)[3].x == doctest::Approx(11.0f));
}

TEST_CASE("Transform::from_matrix recovers position, rotation and scale") {
    Transform t;
    t.position = {1.0f, 2.0f, 3.0f};
    t.rotation = glm::angleAxis(glm::radians(75.0f), glm::normalize(vec3(1.0f, 2.0f, 3.0f)));
    t.scale = {2.0f, 0.5f, 3.0f};
    const Transform back = Transform::from_matrix(t.matrix());
    CHECK(back.position.x == doctest::Approx(1.0f));
    CHECK(back.scale.x == doctest::Approx(2.0f));
    CHECK(back.scale.y == doctest::Approx(0.5f));
    CHECK(back.scale.z == doctest::Approx(3.0f));
    CHECK(std::abs(glm::dot(back.rotation, t.rotation)) == doctest::Approx(1.0f).epsilon(1e-5)); // q and -q are the same
}

TEST_CASE("from_matrix handles a mirror and a collapsed axis") {
    Transform mirror;
    mirror.scale = {-1.0f, 1.0f, 1.0f};
    const mat4 m = Transform::from_matrix(mirror.matrix()).matrix();
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) CHECK(m[c][r] == doctest::Approx(mirror.matrix()[c][r]).epsilon(1e-5));

    Transform flat;
    flat.scale = {1.0f, 0.0f, 1.0f};
    const Transform back = Transform::from_matrix(flat.matrix());
    CHECK(back.scale.y == 0.0f);
    CHECK(back.rotation == glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
}

TEST_CASE("reparenting moves the entity out of the old parent") {
    World w;
    const Entity p1 = w.create("p1");
    const Entity p2 = w.create("p2");
    const Entity c = w.create("c", p1);
    REQUIRE(w.set_parent(c, p2));
    CHECK(w.parent(c) == p2);
    CHECK_FALSE(has_child(w, p1, c));
    CHECK(has_child(w, p2, c));
    REQUIRE(w.set_parent(c, null_entity));
    CHECK(w.parent(c) == null_entity);
    CHECK_FALSE(has_child(w, p2, c));
}

TEST_CASE("an entity cannot become its own ancestor") {
    World w;
    const Entity a = w.create("a");
    const Entity b = w.create("b", a);
    const Entity c = w.create("c", b);
    CHECK_FALSE(w.set_parent(a, a));
    CHECK_FALSE(w.set_parent(a, c));
    CHECK_FALSE(w.set_parent(a, b));
    CHECK(w.parent(a) == null_entity); // nothing changed
    CHECK(w.is_ancestor(a, c));
    CHECK_FALSE(w.is_ancestor(c, a));
}

TEST_CASE("destroying removes the whole subtree and leaves the parent's list") {
    World w;
    const Entity root = w.create("root");
    const Entity mid = w.create("mid", root);
    const Entity leaf = w.create("leaf", mid);
    const Entity other = w.create("other", root);

    w.destroy(mid);
    CHECK_FALSE(w.valid(mid));
    CHECK_FALSE(w.valid(leaf));
    CHECK(w.valid(other));
    REQUIRE(w.children(root).size() == 1);
    CHECK(w.children(root)[0] == other);
}

TEST_CASE("destroying an invalid entity is harmless") {
    World w;
    const Entity e = w.create();
    w.destroy(e);
    w.destroy(e);
    CHECK_FALSE(w.valid(e));
}

TEST_CASE("world matrix composes parent and child transforms") {
    World w;
    const Entity parent = w.create("parent");
    const Entity child = w.create("child", parent);
    w.get<Transform>(parent).position = {10.0f, 0.0f, 0.0f};
    w.get<Transform>(parent).scale = vec3(2.0f);
    w.get<Transform>(child).position = {1.0f, 0.0f, 0.0f};

    const vec3 origin = vec3(w.world_matrix(child) * vec4(0.0f, 0.0f, 0.0f, 1.0f));
    CHECK(origin.x == doctest::Approx(12.0f)); // parent at 10, child offset 1 scaled by 2
    CHECK(origin.y == doctest::Approx(0.0f));
}

TEST_CASE("rotation applies before translation") {
    World w;
    const Entity e = w.create();
    auto& t = w.get<Transform>(e);
    t.position = {0.0f, 5.0f, 0.0f};
    t.rotation = glm::angleAxis(glm::radians(90.0f), vec3(0.0f, 0.0f, 1.0f));
    const vec3 p = vec3(w.world_matrix(e) * vec4(1.0f, 0.0f, 0.0f, 1.0f));
    CHECK(p.x == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(p.y == doctest::Approx(6.0f));
}

TEST_CASE("components can be added and queried through the world") {
    struct Tag {
        int value;
    };
    World w;
    const Entity e = w.create();
    CHECK_FALSE(w.has<Tag>(e));
    w.add<Tag>(e, 7);
    CHECK(w.has<Tag>(e));
    CHECK(w.get<Tag>(e).value == 7);
}
