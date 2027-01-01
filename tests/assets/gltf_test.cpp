#include "brezel/assets/gltf.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

using namespace brezel;
namespace fs = std::filesystem;

namespace {

// One triangle (0,0,0) (1,0,0) (0,1,0), counter-clockwise seen from +Z, positions only. `node_extra` is spliced into
// the node object, e.g. a translation or a mirroring scale.
fs::path write_triangle(const std::string& name, const std::string& node_extra) {
    const std::string json = R"({
  "asset": {"version": "2.0"},
  "scene": 0,
  "scenes": [{"nodes": [0]}],
  "nodes": [{"mesh": 0)" + node_extra + R"(}],
  "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
  "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"}],
  "bufferViews": [{"buffer": 0, "byteLength": 36}],
  "buffers": [{"byteLength": 36, "uri": "data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}]
})";
    const fs::path path = fs::temp_directory_path() / ("brezel_test_" + name + ".gltf");
    std::ofstream(path) << json;
    return path;
}

} // namespace

TEST_CASE("a missing file is an error, not a crash") {
    const auto model = load_gltf(fs::temp_directory_path() / "brezel_no_such_model.gltf");
    CHECK_FALSE(model.has_value());
}

TEST_CASE("a bare triangle loads with a generated +Z normal") {
    const auto path = write_triangle("plain", "");
    const auto model = load_gltf(path);
    REQUIRE(model.has_value());
    REQUIRE(model->primitives.size() == 1);

    const auto& mesh = model->primitives[0].mesh;
    REQUIRE(mesh.vertices.size() == 3);
    REQUIRE(mesh.indices.size() == 3);
    for (const auto& v : mesh.vertices) {
        CHECK(v.normal.x == doctest::Approx(0.0f));
        CHECK(v.normal.y == doctest::Approx(0.0f));
        CHECK(v.normal.z == doctest::Approx(1.0f));
    }
    fs::remove(path);
}

TEST_CASE("the node transform is baked into the vertices") {
    const auto path = write_triangle("moved", R"(, "translation": [5, 0, 0])");
    const auto model = load_gltf(path);
    REQUIRE(model.has_value());

    const auto& vertices = model->primitives[0].mesh.vertices;
    const float min_x = std::ranges::min(vertices, {}, [](const rhi::Vertex& v) { return v.position.x; }).position.x;
    CHECK(min_x == doctest::Approx(5.0f));
    fs::remove(path);
}

TEST_CASE("a mirroring transform keeps the triangle facing the same way") {
    const auto path = write_triangle("mirrored", R"(, "scale": [-1, 1, 1])");
    const auto model = load_gltf(path);
    REQUIRE(model.has_value());

    // Mirroring reverses winding; the loader must swap indices back so the front face still points to +Z.
    const auto& mesh = model->primitives[0].mesh;
    const auto& a = mesh.vertices[mesh.indices[0]].position;
    const auto& b = mesh.vertices[mesh.indices[1]].position;
    const auto& c = mesh.vertices[mesh.indices[2]].position;
    CHECK(glm::cross(b - a, c - a).z > 0.0f);
    fs::remove(path);
}

TEST_CASE("a malformed file reports an error") {
    const fs::path path = fs::temp_directory_path() / "brezel_test_broken.gltf";
    std::ofstream(path) << "{ this is not json";
    CHECK_FALSE(load_gltf(path).has_value());
    fs::remove(path);
}

TEST_CASE("the Suzanne sample model loads with valid, unit-length normals") {
    const auto model = load_gltf(fs::path(BREZEL_ASSET_DIR) / "models" / "suzanne" / "Suzanne.gltf");
    REQUIRE(model.has_value());
    REQUIRE_FALSE(model->primitives.empty());

    const auto& mesh = model->primitives[0].mesh;
    CHECK(mesh.indices.size() == 11808);
    for (const u32 index : mesh.indices) REQUIRE(index < mesh.vertices.size());
    for (const auto& v : mesh.vertices) REQUIRE(glm::length(v.normal) == doctest::Approx(1.0f).epsilon(1e-3));
}
