#include "brezel/reflect/serialize.hpp"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace brezel;

namespace {

enum class LightKind : u8 { Point, Spot, Directional };

struct Transform {
    vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 scale{1.0f};
};

struct Light {
    LightKind kind = LightKind::Point;
    vec3 colour{1.0f};
    float intensity = 1.0f;
    bool shadows = false;
};

struct Node {
    std::string name;
    i32 layer = 0;
    u64 id = 0;
    double weight = 0.5;
    Transform transform;
    std::vector<Light> lights;
    std::vector<float> samples;
    float runtime_only = 7.0f;
};

} // namespace

BREZEL_REFLECT(Transform, position, rotation, scale)
BREZEL_REFLECT_ENUM(LightKind, {"Point", LightKind::Point}, {"Spot", LightKind::Spot},
                    {"Directional", LightKind::Directional})
BREZEL_REFLECT(Light, kind, colour, intensity, shadows)

template <> struct brezel::reflect::Reflect<Node> {
    static constexpr const char* name = "Node";
    static void describe(TypeBuilder<Node>& b) {
        b.field("name", &Node::name).tooltip("Shown in the hierarchy");
        b.field("layer", &Node::layer);
        b.field("id", &Node::id).read_only();
        b.field("weight", &Node::weight).range(0.0f, 1.0f);
        b.field("transform", &Node::transform);
        b.field("lights", &Node::lights);
        b.field("samples", &Node::samples);
        b.field("runtime_only", &Node::runtime_only).transient();
    }
};

TEST_CASE("type info lists fields in declaration order with their kinds") {
    const auto& info = reflect::type_info<Light>();
    REQUIRE(info.fields.size() == 4);
    CHECK(info.name == "Light");
    CHECK(info.fields[0].name == "kind");
    CHECK(info.fields[0].desc.kind == reflect::Kind::Enum);
    CHECK(info.fields[1].desc.kind == reflect::Kind::Vec3);
    CHECK(info.fields[2].desc.kind == reflect::Kind::F32);
    CHECK(info.fields[3].desc.kind == reflect::Kind::Bool);
}

TEST_CASE("field attributes are recorded for the inspector") {
    const auto& info = reflect::type_info<Node>();
    const auto* weight = info.find_field("weight");
    REQUIRE(weight != nullptr);
    CHECK(weight->min.value() == 0.0f);
    CHECK(weight->max.value() == 1.0f);
    CHECK(info.find_field("id")->read_only);
    CHECK(info.find_field("name")->tooltip == "Shown in the hierarchy");
    CHECK_FALSE(info.find_field("runtime_only")->serialised);
    CHECK(info.find_field("nope") == nullptr);
}

TEST_CASE("field access reads and writes the real member") {
    Light light;
    const auto* f = reflect::type_info<Light>().find_field("intensity");
    *static_cast<float*>(f->access(&light)) = 4.5f;
    CHECK(light.intensity == 4.5f);
}

TEST_CASE("a struct round trips through text") {
    Node original;
    original.name = "Key light \"main\"\n";
    original.layer = -3;
    original.id = 18446744073709551615ull;
    original.weight = 0.25;
    original.transform.position = {1.5f, -2.0f, 0.1f};
    original.transform.rotation = glm::quat(0.5f, 0.5f, 0.5f, 0.5f);
    original.lights = {Light{LightKind::Spot, {0.2f, 0.4f, 0.8f}, 12.5f, true}, Light{}};
    original.samples = {0.1f, 0.2f, 0.3f};

    const std::string text = reflect::serialise(original);
    const auto loaded = reflect::deserialise<Node>(text);
    REQUIRE(loaded.has_value());

    CHECK(loaded->name == original.name);
    CHECK(loaded->layer == -3);
    CHECK(loaded->id == original.id);
    CHECK(loaded->weight == 0.25);
    CHECK(loaded->transform.position == original.transform.position);
    CHECK(loaded->transform.rotation == original.transform.rotation);
    REQUIRE(loaded->lights.size() == 2);
    CHECK(loaded->lights[0].kind == LightKind::Spot);
    CHECK(loaded->lights[0].colour == vec3(0.2f, 0.4f, 0.8f));
    CHECK(loaded->lights[0].intensity == 12.5f);
    CHECK(loaded->lights[0].shadows);
    CHECK(loaded->samples == original.samples);
}

TEST_CASE("floats are written in their shortest readable form") {
    Light light;
    light.intensity = 0.1f;
    light.colour = {0.5f, 0.25f, 1.0f};
    const std::string text = reflect::serialise(light);
    CHECK(text.find("0.1") != std::string::npos);
    CHECK(text.find("0.10000000149") == std::string::npos);
    CHECK(text.find("\"kind\": \"Point\"") != std::string::npos);
}

TEST_CASE("fields marked transient are not written") {
    Node node;
    node.runtime_only = 123.0f;
    CHECK(reflect::serialise(node).find("runtime_only") == std::string::npos);
}

TEST_CASE("missing fields keep their defaults, so older files still load") {
    const auto light = reflect::deserialise<Light>(R"({"intensity": 3.0})");
    REQUIRE(light.has_value());
    CHECK(light->intensity == 3.0f);
    CHECK(light->kind == LightKind::Point);
    CHECK(light->colour == vec3(1.0f));
}

TEST_CASE("unknown fields are skipped, not an error") {
    const auto light = reflect::deserialise<Light>(R"({"intensity": 2.0, "from_the_future": [1, 2, 3]})");
    REQUIRE(light.has_value());
    CHECK(light->intensity == 2.0f);
}

TEST_CASE("a wrong type is an error that names the path") {
    const auto light = reflect::deserialise<Light>(R"({"colour": [1.0, "red", 0.0]})");
    REQUIRE_FALSE(light.has_value());
    CHECK(light.error().message.find("Light.colour[1]") != std::string::npos);
    CHECK(light.error().message.find("number") != std::string::npos);
}

TEST_CASE("a wrong vector length is an error") {
    const auto light = reflect::deserialise<Light>(R"({"colour": [1.0, 0.5]})");
    CHECK_FALSE(light.has_value());
}

TEST_CASE("an unknown enum name lists the valid ones") {
    const auto light = reflect::deserialise<Light>(R"({"kind": "Laser"})");
    REQUIRE_FALSE(light.has_value());
    CHECK(light.error().message.find("Laser") != std::string::npos);
    CHECK(light.error().message.find("Point, Spot, Directional") != std::string::npos);
}

TEST_CASE("an enum can also be given as its number") {
    const auto light = reflect::deserialise<Light>(R"({"kind": 2})");
    REQUIRE(light.has_value());
    CHECK(light->kind == LightKind::Directional);
}

TEST_CASE("integer range is checked") {
    CHECK_FALSE(reflect::deserialise<Node>(R"({"layer": 3000000000})").has_value());
    CHECK_FALSE(reflect::deserialise<Node>(R"({"layer": 1.5})").has_value());
    CHECK_FALSE(reflect::deserialise<Node>(R"({"id": -1})").has_value());
    CHECK(reflect::deserialise<Node>(R"({"layer": -2147483648})").has_value());
}

TEST_CASE("nested paths appear in errors") {
    const auto node = reflect::deserialise<Node>(R"({"lights": [{}, {"intensity": "bright"}]})");
    REQUIRE_FALSE(node.has_value());
    CHECK(node.error().message.find("Node.lights[1].intensity") != std::string::npos);
}

TEST_CASE("text that is not JSON is an error, not a crash") {
    CHECK_FALSE(reflect::deserialise<Light>("{ not json").has_value());
    CHECK_FALSE(reflect::deserialise<Light>("").has_value());
    CHECK_FALSE(reflect::deserialise<Light>("[1, 2]").has_value()); // valid JSON, but not an object
}

TEST_CASE("arrays can be resized and have elements erased through their description") {
    Node node;
    node.samples = {1.0f, 2.0f, 3.0f};
    const auto& array = *reflect::type_info<Node>().find_field("samples")->desc.array;
    REQUIRE(array.size(&node.samples) == 3);

    array.erase(&node.samples, 1);
    REQUIRE(node.samples.size() == 2);
    CHECK(node.samples[0] == 1.0f);
    CHECK(node.samples[1] == 3.0f);

    array.resize(&node.samples, 4);
    CHECK(node.samples.size() == 4);
    *static_cast<float*>(array.at(&node.samples, 3)) = 9.0f;
    CHECK(node.samples[3] == 9.0f);
}

TEST_CASE("enum values are read and written as numbers whatever their size") {
    Light light;
    const auto& desc = reflect::type_info<Light>().find_field("kind")->desc;
    CHECK(reflect::enum_get(desc, &light.kind) == 0);
    reflect::enum_set(desc, &light.kind, 2);
    CHECK(light.kind == LightKind::Directional);
    CHECK(reflect::enum_get(desc, &light.kind) == 2);
}

TEST_CASE("non-finite floats are written as null and read back as NaN") {
    Light light;
    light.intensity = std::numeric_limits<float>::infinity();
    const std::string text = reflect::serialise(light);
    CHECK(text.find("null") != std::string::npos);
    const auto loaded = reflect::deserialise<Light>(text);
    REQUIRE(loaded.has_value());
    CHECK(loaded->intensity != loaded->intensity); // NaN
}
