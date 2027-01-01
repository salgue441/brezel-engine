#include "brezel/world/world.hpp"

#include "brezel/core/assert.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <utility>

namespace brezel {

mat4 Transform::matrix() const {
    return glm::translate(mat4(1.0f), position) * glm::mat4_cast(rotation) * glm::scale(mat4(1.0f), scale);
}

Transform Transform::from_matrix(const mat4& m) {
    Transform t;
    t.position = vec3(m[3]);
    const vec3 c0(m[0]), c1(m[1]), c2(m[2]);
    t.scale = {glm::length(c0), glm::length(c1), glm::length(c2)};
    if (glm::determinant(mat3(m)) < 0.0f) t.scale.x = -t.scale.x; // a mirror: put it on one axis
    if (t.scale.x == 0.0f || t.scale.y == 0.0f || t.scale.z == 0.0f) return t; // collapsed: no rotation to recover
    t.rotation = glm::normalize(glm::quat_cast(mat3(c0 / t.scale.x, c1 / t.scale.y, c2 / t.scale.z)));
    return t;
}

Entity World::create(std::string name, Entity parent) {
    const Entity entity = registry_.create();
    registry_.emplace<Name>(entity, Name{std::move(name)});
    registry_.emplace<Transform>(entity);
    registry_.emplace<Relationship>(entity);
    roots_.push_back(entity);
    if (parent != null_entity) {
        const bool ok = set_parent(entity, parent);
        BREZEL_ASSERT(ok, "World::create: parent is not a valid entity");
        (void)ok;
    }
    return entity;
}

void World::detach(Entity child) {
    const Entity old_parent = registry_.get<Relationship>(child).parent;
    auto& list = old_parent != null_entity ? registry_.get<Relationship>(old_parent).children : roots_;
    list.erase(std::remove(list.begin(), list.end(), child), list.end());
}

void World::destroy(Entity entity) {
    if (!valid(entity)) return;
    detach(entity);
    // Depth first. The child lists are read before each entity goes, and nothing else edits them.
    std::vector<Entity> stack{entity};
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        for (const Entity child : registry_.get<Relationship>(e).children) stack.push_back(child);
        registry_.destroy(e);
    }
}

bool World::is_ancestor(Entity ancestor, Entity entity) const {
    for (Entity e = registry_.get<Relationship>(entity).parent; e != null_entity; e = registry_.get<Relationship>(e).parent)
        if (e == ancestor) return true;
    return false;
}

bool World::set_parent(Entity child, Entity parent, bool keep_world) {
    if (!valid(child)) return false;
    if (parent != null_entity) {
        if (!valid(parent) || parent == child || is_ancestor(child, parent)) return false;
    }

    const mat4 world_before = keep_world ? world_matrix(child) : mat4(1.0f);

    detach(child);
    registry_.get<Relationship>(child).parent = parent;
    if (parent != null_entity) registry_.get<Relationship>(parent).children.push_back(child);
    else roots_.push_back(child);

    if (keep_world) {
        const mat4 parent_world = parent != null_entity ? world_matrix(parent) : mat4(1.0f);
        registry_.get<Transform>(child) = Transform::from_matrix(glm::inverse(parent_world) * world_before);
    }
    return true;
}

mat4 World::world_matrix(Entity entity) const {
    mat4 m = registry_.get<Transform>(entity).matrix();
    for (Entity p = registry_.get<Relationship>(entity).parent; p != null_entity; p = registry_.get<Relationship>(p).parent)
        m = registry_.get<Transform>(p).matrix() * m;
    return m;
}

} // namespace brezel
