#pragma once

#include "brezel/core/math.hpp"
#include "brezel/core/types.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// Reflection without code generation. A type describes its fields once; the serialiser, and later the inspector, read
// that description. Two ways to describe a type:
//
//   struct Light { vec3 colour{1.0f}; float intensity = 1.0f; };
//   BREZEL_REFLECT(Light, colour, intensity)            // plain fields, at global scope
//
//   template <> struct brezel::reflect::Reflect<Light> { // fields with attributes
//       static constexpr const char* name = "Light";
//       static void describe(TypeBuilder<Light>& b) { b.field("intensity", &Light::intensity).range(0.0f, 100.0f); }
//   };
//
// Supported field types: bool, 32 and 64 bit integers, float, double, std::string, vec2, vec3, vec4, quat, enums
// (described with BREZEL_REFLECT_ENUM), other reflected structs, and std::vector of any of these.

namespace brezel::reflect {

struct TypeInfo;
struct EnumInfo;
struct ArrayInfo;

enum class Kind : u8 { Bool, I32, U32, I64, U64, F32, F64, String, Vec2, Vec3, Vec4, Quat, Enum, Struct, Array };

// What a value is, enough to read and write it without knowing its C++ type.
struct TypeDesc {
    Kind kind = Kind::Bool;
    const TypeInfo* type = nullptr;       // Struct
    const EnumInfo* enumeration = nullptr; // Enum
    usize enum_size = 0;                   // Enum: sizeof the underlying integer
    bool enum_signed = true;               // Enum: whether that integer is signed
    std::shared_ptr<const ArrayInfo> array; // Array
};

struct EnumInfo {
    std::string name;
    std::vector<std::pair<std::string, i64>> values;

    const std::string* name_of(i64 value) const {
        for (const auto& [n, v] : values)
            if (v == value) return &n;
        return nullptr;
    }
    std::optional<i64> value_of(const std::string& text) const {
        for (const auto& [n, v] : values)
            if (n == text) return v;
        return std::nullopt;
    }
};

struct ArrayInfo {
    TypeDesc element;
    usize (*size)(const void* array) = nullptr;
    void (*resize)(void* array, usize count) = nullptr;
    void* (*at)(void* array, usize index) = nullptr;
    void (*erase)(void* array, usize index) = nullptr;
};

// The number stored in an enum value, whatever its underlying type, and the reverse. Assumes little endian.
inline i64 enum_get(const TypeDesc& desc, const void* value) {
    switch (desc.enum_size) {
    case 1: return desc.enum_signed ? i64{*static_cast<const i8*>(value)} : i64{*static_cast<const u8*>(value)};
    case 2: {
        if (desc.enum_signed) {
            i16 s;
            std::memcpy(&s, value, 2);
            return s;
        }
        u16 u;
        std::memcpy(&u, value, 2);
        return u;
    }
    case 4: {
        if (desc.enum_signed) {
            i32 s;
            std::memcpy(&s, value, 4);
            return s;
        }
        u32 u;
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
inline void enum_set(const TypeDesc& desc, void* value, i64 v) { std::memcpy(value, &v, desc.enum_size); }

struct FieldInfo {
    std::string name;
    TypeDesc desc;
    std::function<void*(void*)> access; // object pointer to the field's address

    // Hints for the inspector; the serialiser only looks at `serialised`.
    std::optional<float> min;
    std::optional<float> max;
    std::string tooltip;
    bool read_only = false;
    bool serialised = true;

    const void* access_const(const void* object) const { return access(const_cast<void*>(object)); }
};

struct TypeInfo {
    std::string name;
    usize size = 0;
    std::vector<FieldInfo> fields;

    const FieldInfo* find_field(const std::string& field_name) const {
        for (const auto& f : fields)
            if (f.name == field_name) return &f;
        return nullptr;
    }
};

// Specialise for each reflected struct (BREZEL_REFLECT does it for plain fields) or enum.
template <class T> struct Reflect;

template <class T> const TypeInfo& type_info();
template <class T> const EnumInfo& enum_info();
template <class T> TypeDesc describe_type();

// Chainable attribute setters returned by TypeBuilder::field.
class FieldAttributes {
public:
    explicit FieldAttributes(FieldInfo& field) : field_(field) {}
    FieldAttributes& range(float min, float max) {
        field_.min = min;
        field_.max = max;
        return *this;
    }
    FieldAttributes& tooltip(std::string text) {
        field_.tooltip = std::move(text);
        return *this;
    }
    FieldAttributes& read_only() {
        field_.read_only = true;
        return *this;
    }
    // Keep the field out of saved files (runtime-only state).
    FieldAttributes& transient() {
        field_.serialised = false;
        return *this;
    }

private:
    FieldInfo& field_;
};

template <class T> class TypeBuilder {
public:
    explicit TypeBuilder(const char* name) {
        info_.name = name;
        info_.size = sizeof(T);
    }

    template <class M> FieldAttributes field(const char* name, M T::*member) {
        FieldInfo f;
        f.name = name;
        f.desc = describe_type<M>();
        f.access = [member](void* object) -> void* { return &(static_cast<T*>(object)->*member); };
        info_.fields.push_back(std::move(f));
        return FieldAttributes(info_.fields.back());
    }

    TypeInfo build() { return std::move(info_); }

private:
    TypeInfo info_;
};

template <class E> class EnumBuilder {
public:
    explicit EnumBuilder(const char* name) { info_.name = name; }
    EnumBuilder& value(const char* name, E v) {
        info_.values.emplace_back(name, static_cast<i64>(v));
        return *this;
    }
    EnumInfo build() { return std::move(info_); }

private:
    EnumInfo info_;
};

namespace detail {

template <class T> struct is_vector : std::false_type {};
template <class U, class A> struct is_vector<std::vector<U, A>> : std::true_type {};

template <class V> ArrayInfo make_array_info() {
    using Elem = typename V::value_type;
    static_assert(!std::is_same_v<Elem, bool>, "std::vector<bool> is not supported; use std::vector<u8> or a struct");
    ArrayInfo a;
    a.element = describe_type<Elem>();
    a.size = [](const void* array) { return static_cast<const V*>(array)->size(); };
    a.resize = [](void* array, usize count) { static_cast<V*>(array)->resize(count); };
    a.at = [](void* array, usize index) -> void* { return &(*static_cast<V*>(array))[index]; };
    a.erase = [](void* array, usize index) {
        auto& v = *static_cast<V*>(array);
        v.erase(v.begin() + static_cast<std::ptrdiff_t>(index));
    };
    return a;
}

} // namespace detail

template <class T> TypeDesc describe_type() {
    TypeDesc d;
    if constexpr (std::is_same_v<T, bool>) d.kind = Kind::Bool;
    else if constexpr (std::is_same_v<T, i32>) d.kind = Kind::I32;
    else if constexpr (std::is_same_v<T, u32>) d.kind = Kind::U32;
    else if constexpr (std::is_same_v<T, i64>) d.kind = Kind::I64;
    else if constexpr (std::is_same_v<T, u64>) d.kind = Kind::U64;
    else if constexpr (std::is_same_v<T, float>) d.kind = Kind::F32;
    else if constexpr (std::is_same_v<T, double>) d.kind = Kind::F64;
    else if constexpr (std::is_same_v<T, std::string>) d.kind = Kind::String;
    else if constexpr (std::is_same_v<T, vec2>) d.kind = Kind::Vec2;
    else if constexpr (std::is_same_v<T, vec3>) d.kind = Kind::Vec3;
    else if constexpr (std::is_same_v<T, vec4>) d.kind = Kind::Vec4;
    else if constexpr (std::is_same_v<T, glm::quat>) d.kind = Kind::Quat;
    else if constexpr (std::is_enum_v<T>) {
        d.kind = Kind::Enum;
        d.enumeration = &enum_info<T>();
        d.enum_size = sizeof(T);
        d.enum_signed = std::is_signed_v<std::underlying_type_t<T>>;
    } else if constexpr (detail::is_vector<T>::value) {
        d.kind = Kind::Array;
        d.array = std::make_shared<const ArrayInfo>(detail::make_array_info<T>());
    } else {
        d.kind = Kind::Struct;
        d.type = &type_info<T>();
    }
    return d;
}

template <class T> const TypeInfo& type_info() {
    static const TypeInfo info = [] {
        TypeBuilder<T> builder(Reflect<T>::name);
        Reflect<T>::describe(builder);
        return builder.build();
    }();
    return info;
}

template <class E> const EnumInfo& enum_info() {
    static const EnumInfo info = [] {
        EnumBuilder<E> builder(Reflect<E>::name);
        Reflect<E>::describe(builder);
        return builder.build();
    }();
    return info;
}

} // namespace brezel::reflect

// --- macros -----------------------------------------------------------------------------------------------------

#define BREZEL_DETAIL_FE_1(m, t, a) m(t, a)
#define BREZEL_DETAIL_FE_2(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_1(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_3(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_2(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_4(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_3(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_5(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_4(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_6(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_5(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_7(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_6(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_8(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_7(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_9(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_8(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_10(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_9(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_11(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_10(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_12(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_11(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_13(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_12(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_14(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_13(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_15(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_14(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_FE_16(m, t, a, ...) m(t, a) BREZEL_DETAIL_FE_15(m, t, __VA_ARGS__)
#define BREZEL_DETAIL_PICK(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, _14, _15, _16, NAME, ...) NAME
#define BREZEL_DETAIL_FOR_EACH(m, t, ...)                                                                           \
    BREZEL_DETAIL_PICK(__VA_ARGS__, BREZEL_DETAIL_FE_16, BREZEL_DETAIL_FE_15, BREZEL_DETAIL_FE_14,                  \
                       BREZEL_DETAIL_FE_13, BREZEL_DETAIL_FE_12, BREZEL_DETAIL_FE_11, BREZEL_DETAIL_FE_10,          \
                       BREZEL_DETAIL_FE_9, BREZEL_DETAIL_FE_8, BREZEL_DETAIL_FE_7, BREZEL_DETAIL_FE_6,              \
                       BREZEL_DETAIL_FE_5, BREZEL_DETAIL_FE_4, BREZEL_DETAIL_FE_3, BREZEL_DETAIL_FE_2,              \
                       BREZEL_DETAIL_FE_1)(m, t, __VA_ARGS__)

// The parameter must not be called `field`: it would also replace the `.field(` method name in the body.
#define BREZEL_DETAIL_FIELD(Type, member) builder.field(#member, &Type::member);

// Describes a struct whose fields need no attributes. Use at global scope, after the struct's definition. Up to 16 fields.
#define BREZEL_REFLECT(Type, ...)                                                                                  \
    template <> struct brezel::reflect::Reflect<Type> {                                                            \
        static constexpr const char* name = #Type;                                                                 \
        static void describe(::brezel::reflect::TypeBuilder<Type>& builder) {                                      \
            BREZEL_DETAIL_FOR_EACH(BREZEL_DETAIL_FIELD, Type, __VA_ARGS__)                                         \
        }                                                                                                          \
    };

// Describes an enum by listing its values: BREZEL_REFLECT_ENUM(LightKind, {"Point", LightKind::Point}, ...) at global scope.
#define BREZEL_REFLECT_ENUM(Type, ...)                                                                             \
    template <> struct brezel::reflect::Reflect<Type> {                                                            \
        static constexpr const char* name = #Type;                                                                 \
        static void describe(::brezel::reflect::EnumBuilder<Type>& builder) {                                      \
            for (const auto& [n, v] : std::initializer_list<std::pair<const char*, Type>>{__VA_ARGS__})            \
                builder.value(n, v);                                                                               \
        }                                                                                                          \
    };
