#include "brezel/assets/gltf.hpp"

#include "brezel/core/log.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <tiny_gltf.h>

#include <cstring>
#include <format>
#include <string>

namespace brezel {

namespace {

constexpr int kMaxNodeDepth = 64; // a malformed file could make the node graph loop

// Textures are not used yet, so skip decoding them (and do not fail on image files that are not shipped).
bool skip_image(tinygltf::Image*, int, std::string*, std::string*, int, int, const unsigned char*, int, void*) {
    return true;
}

// Textures are ignored for now, so tinygltf's complaints about image files that are not shipped are noise. Every other
// warning is kept.
std::string without_missing_texture_warnings(const std::string& warning) {
    std::string kept;
    size_t start = 0;
    while (start < warning.size()) {
        size_t end = warning.find('\n', start);
        if (end == std::string::npos) end = warning.size();
        const std::string line = warning.substr(start, end - start);
        const bool noise = line.starts_with("File not found") || line.starts_with("Failed to load external 'uri' for image");
        if (!noise && !line.empty()) kept += (kept.empty() ? "" : "; ") + line;
        start = end + 1;
    }
    return kept;
}

// A bounds-checked strided view of an accessor's bytes.
struct View {
    const unsigned char* data = nullptr;
    size_t stride = 0;
    size_t count = 0;
};

Result<View> view_of(const tinygltf::Model& model, int accessor_index, size_t element_bytes) {
    if (accessor_index < 0 || accessor_index >= static_cast<int>(model.accessors.size())) return fail("bad accessor index");
    const auto& accessor = model.accessors[static_cast<size_t>(accessor_index)];
    if (accessor.bufferView < 0 || accessor.bufferView >= static_cast<int>(model.bufferViews.size()))
        return fail("accessor without a buffer view (sparse or empty accessors are not supported)");
    const auto& view = model.bufferViews[static_cast<size_t>(accessor.bufferView)];
    if (view.buffer < 0 || view.buffer >= static_cast<int>(model.buffers.size())) return fail("bad buffer index");
    const auto& buffer = model.buffers[static_cast<size_t>(view.buffer)];

    const int byte_stride = accessor.ByteStride(view);
    if (byte_stride <= 0) return fail("invalid accessor stride");

    View out;
    out.stride = static_cast<size_t>(byte_stride);
    out.count = accessor.count;
    const size_t start = view.byteOffset + accessor.byteOffset;
    if (out.count > 0) {
        const size_t end = start + (out.count - 1) * out.stride + element_bytes;
        if (end > buffer.data.size()) return fail("accessor reads past the end of its buffer");
    }
    out.data = buffer.data.data() + start;
    return out;
}

Result<std::vector<u32>> read_indices(const tinygltf::Model& model, int accessor_index) {
    const auto& accessor = model.accessors[static_cast<size_t>(accessor_index)];
    if (accessor.type != TINYGLTF_TYPE_SCALAR) return fail("indices must be scalar");

    size_t element = 0;
    switch (accessor.componentType) {
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: element = 1; break;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: element = 2; break;
    case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: element = 4; break;
    default: return fail("unsupported index type");
    }
    auto view = view_of(model, accessor_index, element);
    if (!view) return std::unexpected(view.error());

    std::vector<u32> indices(view->count);
    for (size_t i = 0; i < view->count; ++i) {
        const unsigned char* p = view->data + i * view->stride;
        if (element == 1) indices[i] = *p;
        else if (element == 2) indices[i] = static_cast<u32>(p[0]) | static_cast<u32>(p[1]) << 8;
        else std::memcpy(&indices[i], p, 4);
    }
    return indices;
}

Result<std::vector<float>> read_floats(const tinygltf::Model& model, int accessor_index, int type, int components) {
    const auto& accessor = model.accessors[static_cast<size_t>(accessor_index)];
    if (accessor.type != type || accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT)
        return fail("expected a float attribute of a different shape");
    auto view = view_of(model, accessor_index, sizeof(float) * static_cast<size_t>(components));
    if (!view) return std::unexpected(view.error());

    std::vector<float> out(view->count * static_cast<size_t>(components));
    for (size_t i = 0; i < view->count; ++i)
        std::memcpy(&out[i * static_cast<size_t>(components)], view->data + i * view->stride,
                    sizeof(float) * static_cast<size_t>(components));
    return out;
}

mat4 node_matrix(const tinygltf::Node& node) {
    if (node.matrix.size() == 16) {
        mat4 m;
        for (int i = 0; i < 16; ++i) glm::value_ptr(m)[i] = static_cast<float>(node.matrix[static_cast<size_t>(i)]);
        return m;
    }
    mat4 m(1.0f);
    if (node.translation.size() == 3)
        m = glm::translate(m, vec3(static_cast<float>(node.translation[0]), static_cast<float>(node.translation[1]),
                                   static_cast<float>(node.translation[2])));
    if (node.rotation.size() == 4) // glTF stores x, y, z, w; glm::quat takes w first
        m *= glm::mat4_cast(glm::quat(static_cast<float>(node.rotation[3]), static_cast<float>(node.rotation[0]),
                                      static_cast<float>(node.rotation[1]), static_cast<float>(node.rotation[2])));
    if (node.scale.size() == 3)
        m = glm::scale(m, vec3(static_cast<float>(node.scale[0]), static_cast<float>(node.scale[1]),
                               static_cast<float>(node.scale[2])));
    return m;
}

Result<ModelPrimitive> build_primitive(const tinygltf::Model& model, const tinygltf::Primitive& prim, const mat4& world) {
    const auto position_it = prim.attributes.find("POSITION");
    if (position_it == prim.attributes.end()) return fail("primitive has no POSITION");

    auto positions = read_floats(model, position_it->second, TINYGLTF_TYPE_VEC3, 3);
    if (!positions) return std::unexpected(positions.error());
    const size_t vertex_count = positions->size() / 3;

    std::vector<float> normals, uvs;
    if (const auto it = prim.attributes.find("NORMAL"); it != prim.attributes.end()) {
        auto n = read_floats(model, it->second, TINYGLTF_TYPE_VEC3, 3);
        if (!n) return std::unexpected(n.error());
        if (n->size() != positions->size()) return fail("NORMAL count does not match POSITION");
        normals = std::move(*n);
    }
    if (const auto it = prim.attributes.find("TEXCOORD_0"); it != prim.attributes.end()) {
        // Only float UVs are read; quantised ones are skipped rather than failing the whole model.
        if (auto uv = read_floats(model, it->second, TINYGLTF_TYPE_VEC2, 2); uv && uv->size() / 2 == vertex_count)
            uvs = std::move(*uv);
    }

    ModelPrimitive out;
    if (prim.indices >= 0) {
        auto indices = read_indices(model, prim.indices);
        if (!indices) return std::unexpected(indices.error());
        out.mesh.indices = std::move(*indices);
    } else {
        out.mesh.indices.resize(vertex_count);
        for (size_t i = 0; i < vertex_count; ++i) out.mesh.indices[i] = static_cast<u32>(i);
    }
    if (out.mesh.indices.size() % 3 != 0) return fail("index count is not a multiple of 3");
    for (const u32 index : out.mesh.indices)
        if (index >= vertex_count) return fail("an index points past the last vertex");

    const mat3 linear(world);
    const mat3 normal_matrix = glm::transpose(glm::inverse(linear));
    out.mesh.vertices.resize(vertex_count);
    for (size_t i = 0; i < vertex_count; ++i) {
        auto& v = out.mesh.vertices[i];
        v.position = vec3(world * vec4((*positions)[i * 3], (*positions)[i * 3 + 1], (*positions)[i * 3 + 2], 1.0f));
        if (!normals.empty())
            v.normal = glm::normalize(normal_matrix * vec3(normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]));
        if (!uvs.empty()) v.uv = vec2(uvs[i * 2], uvs[i * 2 + 1]);
    }

    // A mirroring transform flips triangle winding; undo that so culling still hides the back faces.
    if (glm::determinant(linear) < 0.0f)
        for (size_t i = 0; i + 2 < out.mesh.indices.size(); i += 3) std::swap(out.mesh.indices[i + 1], out.mesh.indices[i + 2]);

    if (normals.empty()) { // average the face normals at each vertex
        for (auto& v : out.mesh.vertices) v.normal = vec3(0.0f);
        for (size_t i = 0; i + 2 < out.mesh.indices.size(); i += 3) {
            auto& a = out.mesh.vertices[out.mesh.indices[i]];
            auto& b = out.mesh.vertices[out.mesh.indices[i + 1]];
            auto& c = out.mesh.vertices[out.mesh.indices[i + 2]];
            const vec3 face = glm::cross(b.position - a.position, c.position - a.position); // length weights by area
            a.normal += face;
            b.normal += face;
            c.normal += face;
        }
        for (auto& v : out.mesh.vertices)
            v.normal = glm::dot(v.normal, v.normal) > 0.0f ? glm::normalize(v.normal) : vec3(0.0f, 1.0f, 0.0f);
    }

    if (prim.material >= 0 && prim.material < static_cast<int>(model.materials.size())) {
        const auto& f = model.materials[static_cast<size_t>(prim.material)].pbrMetallicRoughness.baseColorFactor;
        if (f.size() == 4)
            out.base_color = vec4(static_cast<float>(f[0]), static_cast<float>(f[1]), static_cast<float>(f[2]),
                                  static_cast<float>(f[3]));
    }
    return out;
}

Result<void> visit(const tinygltf::Model& model, int node_index, const mat4& parent, int depth, Model& out) {
    if (depth > kMaxNodeDepth) return fail("node hierarchy is too deep (or loops)");
    if (node_index < 0 || node_index >= static_cast<int>(model.nodes.size())) return fail("bad node index");
    const auto& node = model.nodes[static_cast<size_t>(node_index)];
    const mat4 world = parent * node_matrix(node);

    if (node.mesh >= 0 && node.mesh < static_cast<int>(model.meshes.size())) {
        for (const auto& prim : model.meshes[static_cast<size_t>(node.mesh)].primitives) {
            if (prim.mode != TINYGLTF_MODE_TRIANGLES) {
                BREZEL_WARN("assets", "skipping a non-triangle primitive (mode {})", prim.mode);
                continue;
            }
            auto built = build_primitive(model, prim, world);
            if (!built) return std::unexpected(built.error());
            out.primitives.push_back(std::move(*built));
        }
    }
    for (const int child : node.children)
        if (auto r = visit(model, child, world, depth + 1, out); !r) return r;
    return {};
}

} // namespace

Result<Model> load_gltf(const std::filesystem::path& path) {
    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(skip_image, nullptr);
    tinygltf::Model gltf;
    std::string error, warning;

    const bool binary = path.extension() == ".glb";
    const bool ok = binary ? loader.LoadBinaryFromFile(&gltf, &error, &warning, path.string())
                           : loader.LoadASCIIFromFile(&gltf, &error, &warning, path.string());
    if (const std::string kept = without_missing_texture_warnings(warning); !kept.empty())
        BREZEL_WARN("assets", "{}: {}", path.filename().string(), kept);
    if (!ok) return fail(std::format("could not load {}: {}", path.string(), error.empty() ? "unknown error" : error));

    Model model;
    const int scene_index = gltf.defaultScene >= 0 ? gltf.defaultScene : 0;
    if (scene_index < static_cast<int>(gltf.scenes.size())) {
        for (const int root : gltf.scenes[static_cast<size_t>(scene_index)].nodes)
            if (auto r = visit(gltf, root, mat4(1.0f), 0, model); !r)
                return fail(std::format("{}: {}", path.filename().string(), r.error().message));
    }
    if (model.primitives.empty()) return fail(std::format("{} contains no triangle meshes", path.filename().string()));
    return model;
}

} // namespace brezel
