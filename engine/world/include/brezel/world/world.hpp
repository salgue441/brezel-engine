#pragma once

#include "brezel/core/math.hpp"
#include "brezel/core/types.hpp"

#include <glm/gtc/quaternion.hpp>

#include <entt/entt.hpp>

#include <span>
#include <string>
#include <vector>

namespace brezel {

using Entity = entt::entity;
inline constexpr Entity null_entity = entt::null;

struct Name {
    std::string value;
};

// Local transform, relative to the parent (or the world for a root).
struct Transform {
    vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 scale{1.0f};

    mat4 matrix() const;

    // Splits a matrix made of translation, rotation and scale. Shear cannot be represented and is dropped.
    static Transform from_matrix(const mat4& m);
};

// Maintained by World; do not edit directly, use World::set_parent.
struct Relationship {
    Entity parent = null_entity;
    std::vector<Entity> children; // in display order
};

// Owns the entities of one scene. Every entity made here has a Name, a Transform and a Relationship.
class World {
public:
    Entity create(std::string name = "Entity", Entity parent = null_entity);

    // Destroys the entity and all its descendants.
    void destroy(Entity entity);

    bool valid(Entity entity) const { return registry_.valid(entity); }
    usize size() const { return registry_.view<const Relationship>().size(); } // every entity has one

    // Moves `child` under `parent` (null_entity makes it a root), as the last child. By default the local transform is
    // kept, so the child's world position changes. With keep_world the local transform is recomputed so the child stays
    // where it is (exact unless a rotated parent has non-uniform scale, which would need shear). Returns false, changing
    // nothing, for an invalid entity or when it would make an entity its own ancestor.
    bool set_parent(Entity child, Entity parent, bool keep_world = false);

    Entity parent(Entity entity) const { return registry_.get<Relationship>(entity).parent; }
    std::span<const Entity> children(Entity entity) const { return registry_.get<Relationship>(entity).children; }
    bool is_ancestor(Entity ancestor, Entity entity) const; // true when `ancestor` is above `entity`

    // Entities without a parent, in display order (creation order, then as reparented).
    std::span<const Entity> roots() const { return roots_; }

    mat4 world_matrix(Entity entity) const;

    // For anything not covered above (components added by other systems, views).
    entt::registry& registry() { return registry_; }
    const entt::registry& registry() const { return registry_; }

    template <class C> C& get(Entity e) { return registry_.get<C>(e); }
    template <class C> const C& get(Entity e) const { return registry_.get<C>(e); }
    template <class C, class... Args> C& add(Entity e, Args&&... args) {
        return registry_.emplace_or_replace<C>(e, std::forward<Args>(args)...);
    }
    template <class C> bool has(Entity e) const { return registry_.all_of<C>(e); }

private:
    void detach(Entity child); // removes it from its parent's children, or from roots_

    entt::registry registry_;
    std::vector<Entity> roots_;
};

} // namespace brezel
