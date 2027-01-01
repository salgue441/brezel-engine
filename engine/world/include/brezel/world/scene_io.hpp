#pragma once

#include "brezel/core/error.hpp"
#include "brezel/world/components.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <string_view>

// Scene files are JSON:
//   { "format": "brezel-scene", "version": 1,
//     "entities": [ { "name": "Cube", "parent": null, "components": { "Transform": { ... } } }, ... ] }
// Entities are listed parents first, in hierarchy order. "parent" is an index into the same list. Components the
// registry does not know are skipped with a warning, so a scene saved by a newer build still opens.

namespace brezel {

// The entities in the order a scene file lists them (parents first, siblings in order). Loading a saved scene creates
// its entities in this same order, so an index into it survives a save and load.
std::vector<Entity> save_order(const World& world);

nlohmann::json world_to_json(const World& world, const ComponentRegistry& components);
std::string save_world(const World& world, const ComponentRegistry& components, int indent = 2);

// Replaces the contents of `world`. On any error the world is left exactly as it was.
Result<void> world_from_json(World& world, const nlohmann::json& document, const ComponentRegistry& components);
Result<void> load_world(World& world, std::string_view text, const ComponentRegistry& components);

// Files. Saving writes a temporary file and renames it, so a crash cannot leave half a scene behind.
Result<void> save_world_file(const World& world, const std::filesystem::path& path, const ComponentRegistry& components);
Result<void> load_world_file(World& world, const std::filesystem::path& path, const ComponentRegistry& components);

} // namespace brezel
