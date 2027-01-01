#pragma once

#include "brezel/core/error.hpp"
#include "brezel/reflect/type_info.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

// Text serialisation of reflected types as JSON.
//   struct -> object, vec3 -> [x, y, z], quat -> [x, y, z, w], enum -> its name, std::vector -> array.
// Loading is forgiving about missing fields (they keep their current value, so old files still load after a field is
// added) and strict about wrong types (an error that names the path, e.g. `Light.colour[1]: expected a number`).
// Fields the file has but the type does not are skipped with a warning.

namespace brezel::reflect {

// Value level, for embedding in a larger document (a scene file holding many components).
nlohmann::json to_json_value(const TypeDesc& desc, const void* value);
Result<void> from_json_value(const TypeDesc& desc, void* value, const nlohmann::json& json, const std::string& path);

// Text level.
std::string serialise(const TypeInfo& type, const void* object, int indent = 2);
Result<void> deserialise(const TypeInfo& type, void* object, std::string_view text);

template <class T> std::string serialise(const T& object, int indent = 2) {
    return serialise(type_info<T>(), &object, indent);
}

// Builds a T from text, starting from its default-constructed state.
template <class T> Result<T> deserialise(std::string_view text) {
    T object{};
    if (auto r = deserialise(type_info<T>(), &object, text); !r) return std::unexpected(r.error());
    return object;
}

} // namespace brezel::reflect
