#pragma once

#include "brezel/reflect/type_info.hpp"
#include "brezel/world/world.hpp"

#include <span>
#include <string_view>
#include <vector>

template <> struct brezel::reflect::Reflect<brezel::Name> {
    static constexpr const char* name = "Name";
    static void describe(TypeBuilder<brezel::Name>& b) { b.field("value", &brezel::Name::value); }
};

template <> struct brezel::reflect::Reflect<brezel::Transform> {
    static constexpr const char* name = "Transform";
    static void describe(TypeBuilder<brezel::Transform>& b) {
        b.field("position", &brezel::Transform::position);
        b.field("rotation", &brezel::Transform::rotation);
        b.field("scale", &brezel::Transform::scale);
    }
};

namespace brezel {

// The components a scene file may contain, found by their reflected name. Name and Relationship are part of every
// entity and are saved separately, so they are not listed here.
class ComponentRegistry {
public:
    struct Entry {
        const reflect::TypeInfo* type;
        const void* (*get)(const entt::registry&, Entity);  // null when the entity lacks it
        void* (*add)(entt::registry&, Entity);              // adds (or resets) and returns the component
        void (*remove)(entt::registry&, Entity);
        bool removable;                                     // false for components every entity must keep (Transform)
    };

    template <class C> void add(bool removable = true) {
        Entry entry;
        entry.type = &reflect::type_info<C>();
        entry.get = [](const entt::registry& r, Entity e) -> const void* { return r.try_get<C>(e); };
        entry.add = [](entt::registry& r, Entity e) -> void* { return &r.emplace_or_replace<C>(e); };
        entry.remove = [](entt::registry& r, Entity e) { r.remove<C>(e); };
        entry.removable = removable;
        entries_.push_back(entry);
    }

    const Entry* find(std::string_view name) const {
        for (const auto& e : entries_)
            if (e.type->name == name) return &e;
        return nullptr;
    }
    std::span<const Entry> entries() const { return entries_; }

private:
    std::vector<Entry> entries_;
};

// The engine's own components (Transform). Systems add theirs as they arrive.
ComponentRegistry default_components();

} // namespace brezel
