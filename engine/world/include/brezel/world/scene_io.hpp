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

nlohmann::json world_to_json(const World& world, const ComponentRegistry& components);
std::string save_world(const World& world, const ComponentRegistry& components, int indent = 2);

// Replaces the contents of `world`. On any error the world is left exactly as it was.
Result<void> world_from_json(World& world, const nlohmann::json& document, const ComponentRegistry& components);
Result<void> load_world(World& world, std::string_view text, const ComponentRegistry& components);

// Files. Saving writes a temporary file and renames it, so a crash cannot leave half a scene behind.
Result<void> save_world_file(const World& world, const std::filesystem::path& path, const ComponentRegistry& components);
Result<void> load_world_file(World& world, const std::filesystem::path& path, const ComponentRegistry& components);

} // namespace brezel
