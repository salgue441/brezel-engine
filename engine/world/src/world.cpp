#include "brezel/world/world.hpp"

#include "brezel/core/assert.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <utility>

namespace brezel {

mat4 Transform::matrix() const {
    return glm::translate(mat4(1.0f), position) * glm::mat4_cast(rotation) * glm::scale(mat4(1.0f), scale);
}

Entity World::create(std::string name, Entity parent) {
    const Entity entity = registry_.create();
    registry_.emplace<Name>(entity, Name{std::move(name)});
    registry_.emplace<Transform>(entity);
    registry_.emplace<Relationship>(entity);
    if (parent != null_entity) {
        if (!set_parent(entity, parent)) BREZEL_ASSERT(false, "World::create: parent is not a valid entity");
    }
    return entity;
}

void World::destroy(Entity entity) {
    if (!valid(entity)) return;
    set_parent(entity, null_entity); // leave the parent's child list
    // Depth first. Copy the child list: destroying a child edits it.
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

bool World::set_parent(Entity child, Entity parent) {
    if (!valid(child)) return false;
    if (parent != null_entity) {
        if (!valid(parent) || parent == child || is_ancestor(child, parent)) return false;
    }

    auto& rel = registry_.get<Relationship>(child);
    if (rel.parent != null_entity) {
        auto& siblings = registry_.get<Relationship>(rel.parent).children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), child), siblings.end());
    }
    rel.parent = parent;
    if (parent != null_entity) registry_.get<Relationship>(parent).children.push_back(child);
    return true;
}

std::vector<Entity> World::roots() const {
    std::vector<Entity> out;
    for (const Entity e : registry_.view<Relationship>())
        if (registry_.get<Relationship>(e).parent == null_entity) out.push_back(e);
    std::reverse(out.begin(), out.end()); // views visit the newest entity first
    return out;
}

mat4 World::world_matrix(Entity entity) const {
    mat4 m = registry_.get<Transform>(entity).matrix();
    for (Entity p = registry_.get<Relationship>(entity).parent; p != null_entity; p = registry_.get<Relationship>(p).parent)
        m = registry_.get<Transform>(p).matrix() * m;
    return m;
}

} // namespace brezel
