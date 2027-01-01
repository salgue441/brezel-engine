#include "brezel/reflect/serialize.hpp"

#include "brezel/core/log.hpp"

#include <cmath>
#include <cstring>
#include <format>
#include <limits>

namespace brezel::reflect {

namespace {

using json = nlohmann::json;

// Shortest text that round-trips the float, so 0.1f is written as 0.1 and not 0.10000000149011612.
json float_value(float f) {
    if (!std::isfinite(f)) return nullptr; // JSON has no NaN or infinity
    return json::parse(std::format("{}", f));
}

json double_value(double d) {
    if (!std::isfinite(d)) return nullptr;
    return json::parse(std::format("{}", d));
}

i64 read_enum(const TypeDesc& desc, const void* value) {
    switch (desc.enum_size) {
    case 1: return desc.enum_signed ? i64{*static_cast<const i8*>(value)} : i64{*static_cast<const u8*>(value)};
    case 2: {
        i16 s;
        u16 u;
        if (desc.enum_signed) {
            std::memcpy(&s, value, 2);
            return s;
        }
        std::memcpy(&u, value, 2);
        return u;
    }
    case 4: {
        i32 s;
        u32 u;
        if (desc.enum_signed) {
            std::memcpy(&s, value, 4);
            return s;
        }
        std::memcpy(&u, value, 4);
        return u;
    }
    default: {
        i64 v;
        std::memcpy(&v, value, 8);
        return v;
    }
    }
}

void write_enum(const TypeDesc& desc, void* value, i64 v) { std::memcpy(value, &v, desc.enum_size); } // little endian

Result<void> type_error(const std::string& path, const char* expected) {
    return fail(std::format("{}: expected {}", path, expected));
}

Result<double> number_at(const json& j, const std::string& path) {
    if (j.is_null()) return std::numeric_limits<double>::quiet_NaN(); // how a non-finite value was written
    if (!j.is_number()) return fail(std::format("{}: expected a number", path));
    return j.get<double>();
}

template <class Vec> Result<void> read_vector(Vec& out, int components, const json& j, const std::string& path) {
    if (!j.is_array() || static_cast<int>(j.size()) != components)
        return fail(std::format("{}: expected an array of {} numbers", path, components));
    for (int i = 0; i < components; ++i) {
        auto n = number_at(j[static_cast<size_t>(i)], std::format("{}[{}]", path, i));
        if (!n) return std::unexpected(n.error());
        out[i] = static_cast<float>(*n);
    }
    return {};
}

std::string enum_choices(const EnumInfo& info) {
    std::string out;
    for (const auto& [name, v] : info.values) out += (out.empty() ? "" : ", ") + name;
    return out;
}

} // namespace

json to_json_value(const TypeDesc& desc, const void* value) {
    switch (desc.kind) {
    case Kind::Bool: return *static_cast<const bool*>(value);
    case Kind::I32: return *static_cast<const i32*>(value);
    case Kind::U32: return *static_cast<const u32*>(value);
    case Kind::I64: return *static_cast<const i64*>(value);
    case Kind::U64: return *static_cast<const u64*>(value);
    case Kind::F32: return float_value(*static_cast<const float*>(value));
    case Kind::F64: return double_value(*static_cast<const double*>(value));
    case Kind::String: return *static_cast<const std::string*>(value);
    case Kind::Vec2: {
        const auto& v = *static_cast<const vec2*>(value);
        return json::array({float_value(v.x), float_value(v.y)});
    }
    case Kind::Vec3: {
        const auto& v = *static_cast<const vec3*>(value);
        return json::array({float_value(v.x), float_value(v.y), float_value(v.z)});
    }
    case Kind::Vec4: {
        const auto& v = *static_cast<const vec4*>(value);
        return json::array({float_value(v.x), float_value(v.y), float_value(v.z), float_value(v.w)});
    }
    case Kind::Quat: {
        const auto& q = *static_cast<const glm::quat*>(value);
        return json::array({float_value(q.x), float_value(q.y), float_value(q.z), float_value(q.w)});
    }
    case Kind::Enum: {
        const i64 v = read_enum(desc, value);
        if (const std::string* name = desc.enumeration->name_of(v)) return *name;
        return v; // a value with no name (for example combined flags) is kept as its number
    }
    case Kind::Struct: {
        json object = json::object();
        for (const auto& field : desc.type->fields)
            if (field.serialised) object[field.name] = to_json_value(field.desc, field.access_const(value));
        return object;
    }
    case Kind::Array: {
        json array = json::array();
        const ArrayInfo& info = *desc.array;
        auto* mutable_array = const_cast<void*>(value); // `at` is shared with the writing path; this only reads
        for (usize i = 0; i < info.size(value); ++i) array.push_back(to_json_value(info.element, info.at(mutable_array, i)));
        return array;
    }
    }
    return nullptr;
}

Result<void> from_json_value(const TypeDesc& desc, void* value, const json& j, const std::string& path) {
    switch (desc.kind) {
    case Kind::Bool:
        if (!j.is_boolean()) return type_error(path, "true or false");
        *static_cast<bool*>(value) = j.get<bool>();
        return {};
    case Kind::I32:
        if (!j.is_number_integer() || j.get<i64>() < std::numeric_limits<i32>::min() ||
            j.get<i64>() > std::numeric_limits<i32>::max())
            return type_error(path, "a 32-bit integer");
        *static_cast<i32*>(value) = j.get<i32>();
        return {};
    case Kind::U32:
        if (!j.is_number_unsigned() || j.get<u64>() > std::numeric_limits<u32>::max())
            return type_error(path, "a non-negative 32-bit integer");
        *static_cast<u32*>(value) = j.get<u32>();
        return {};
    case Kind::I64:
        if (!j.is_number_integer()) return type_error(path, "an integer");
        *static_cast<i64*>(value) = j.get<i64>();
        return {};
    case Kind::U64:
        if (!j.is_number_unsigned()) return type_error(path, "a non-negative integer");
        *static_cast<u64*>(value) = j.get<u64>();
        return {};
    case Kind::F32: {
        auto n = number_at(j, path);
        if (!n) return std::unexpected(n.error());
        *static_cast<float*>(value) = static_cast<float>(*n);
        return {};
    }
    case Kind::F64: {
        auto n = number_at(j, path);
        if (!n) return std::unexpected(n.error());
        *static_cast<double*>(value) = *n;
        return {};
    }
    case Kind::String:
        if (!j.is_string()) return type_error(path, "a string");
        *static_cast<std::string*>(value) = j.get<std::string>();
        return {};
    case Kind::Vec2: return read_vector(*static_cast<vec2*>(value), 2, j, path);
    case Kind::Vec3: return read_vector(*static_cast<vec3*>(value), 3, j, path);
    case Kind::Vec4: return read_vector(*static_cast<vec4*>(value), 4, j, path);
    case Kind::Quat: {
        glm::quat& q = *static_cast<glm::quat*>(value);
        vec4 xyzw(q.x, q.y, q.z, q.w);
        if (auto r = read_vector(xyzw, 4, j, path); !r) return r;
        q = glm::quat(xyzw.w, xyzw.x, xyzw.y, xyzw.z); // glm::quat takes w first
        return {};
    }
    case Kind::Enum: {
        if (j.is_string()) {
            const auto v = desc.enumeration->value_of(j.get<std::string>());
            if (!v)
                return fail(std::format("{}: unknown value '{}' for {} (expected one of: {})", path,
                                        j.get<std::string>(), desc.enumeration->name, enum_choices(*desc.enumeration)));
            write_enum(desc, value, *v);
            return {};
        }
        if (j.is_number_integer()) {
            write_enum(desc, value, j.get<i64>());
            return {};
        }
        return type_error(path, "an enum name");
    }
    case Kind::Struct: {
        if (!j.is_object()) return type_error(path, "an object");
        for (const auto& field : desc.type->fields) {
            if (!field.serialised) continue;
            const auto it = j.find(field.name);
            if (it == j.end()) continue; // absent: keep the current value
            if (auto r = from_json_value(field.desc, field.access(value), *it, std::format("{}.{}", path, field.name)); !r)
                return r;
        }
        for (const auto& item : j.items()) {
            const FieldInfo* known = desc.type->find_field(item.key());
            if (!known || !known->serialised) BREZEL_WARN("reflect", "{}: ignoring unknown field '{}'", path, item.key());
        }
        return {};
    }
    case Kind::Array: {
        if (!j.is_array()) return type_error(path, "an array");
        const ArrayInfo& info = *desc.array;
        info.resize(value, j.size());
        for (usize i = 0; i < j.size(); ++i)
            if (auto r = from_json_value(info.element, info.at(value, i), j[i], std::format("{}[{}]", path, i)); !r) return r;
        return {};
    }
    }
    return fail(std::format("{}: unsupported type", path));
}

std::string serialise(const TypeInfo& type, const void* object, int indent) {
    TypeDesc desc;
    desc.kind = Kind::Struct;
    desc.type = &type;
    return to_json_value(desc, object).dump(indent, ' ', false, json::error_handler_t::replace);
}

Result<void> deserialise(const TypeInfo& type, void* object, std::string_view text) {
    const json parsed = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (parsed.is_discarded()) return fail(std::format("{}: the text is not valid JSON", type.name));
    TypeDesc desc;
    desc.kind = Kind::Struct;
    desc.type = &type;
    return from_json_value(desc, object, parsed, type.name);
}

} // namespace brezel::reflect
