#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/math.hpp"
#include "brezel/rhi/mesh.hpp"

#include <filesystem>
#include <vector>

namespace brezel {

// One drawable piece of a model. Its node transform is already applied to the vertices, so the primitive is in
// model space and needs no transform of its own.
struct ModelPrimitive {
    rhi::MeshData mesh;
    vec4 base_color{1.0f};
};

struct Model {
    std::vector<ModelPrimitive> primitives;
};

// Loads a .gltf or .glb file. Reads triangle primitives with positions, and normals and UVs when present (missing
// normals are generated, flat per face). Materials are reduced to their base colour factor; textures, skins,
// animations and cameras are ignored for now.
Result<Model> load_gltf(const std::filesystem::path& path);

} // namespace brezel
