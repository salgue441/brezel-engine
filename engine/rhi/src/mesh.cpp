#include "brezel/rhi/mesh.hpp"

#include <array>
#include <span>

namespace brezel::rhi {

namespace {

// Appends one square face. `u` x `v` must equal `n` so the quad winds counter-clockwise seen from outside.
void add_face(MeshData& mesh, vec3 n, vec3 u, vec3 v, float h) {
    const auto base = static_cast<u32>(mesh.vertices.size());
    constexpr std::array corners = {std::pair{-1.0f, -1.0f}, std::pair{1.0f, -1.0f}, std::pair{1.0f, 1.0f},
                                    std::pair{-1.0f, 1.0f}};
    for (const auto& [cu, cv] : corners)
        mesh.vertices.push_back({n * h + u * (cu * h) + v * (cv * h), n, {(cu + 1.0f) * 0.5f, (cv + 1.0f) * 0.5f}});
    for (const u32 i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + i);
}

} // namespace

MeshData make_cube(float h) {
    MeshData mesh;
    add_face(mesh, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, h);
    add_face(mesh, {-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, h);
    add_face(mesh, {0, 1, 0}, {0, 0, 1}, {1, 0, 0}, h);
    add_face(mesh, {0, -1, 0}, {1, 0, 0}, {0, 0, 1}, h);
    add_face(mesh, {0, 0, 1}, {1, 0, 0}, {0, 1, 0}, h);
    add_face(mesh, {0, 0, -1}, {0, 1, 0}, {1, 0, 0}, h);
    return mesh;
}

MeshData make_plane(float h) {
    MeshData mesh;
    // A plane has no thickness: build the +Y face of a cube and drop the offset along the normal.
    add_face(mesh, {0, 1, 0}, {0, 0, 1}, {1, 0, 0}, h);
    for (auto& vertex : mesh.vertices) vertex.position.y = 0.0f;
    return mesh;
}

Result<Mesh> Mesh::create(const Context& context, const MeshData& data) {
    if (data.vertices.empty() || data.indices.empty()) return fail("mesh has no geometry");

    Mesh mesh;
    auto vertices = create_buffer_with_data(context, std::as_bytes(std::span(data.vertices)),
                                            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    if (!vertices) return std::unexpected(vertices.error());
    auto indices = create_buffer_with_data(context, std::as_bytes(std::span(data.indices)), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    if (!indices) return std::unexpected(indices.error());

    mesh.vertices_ = std::move(*vertices);
    mesh.indices_ = std::move(*indices);
    mesh.index_count_ = static_cast<u32>(data.indices.size());
    return mesh;
}

void Mesh::draw(VkCommandBuffer cmd) const {
    const VkBuffer vertex_buffer = vertices_.handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer, &offset);
    vkCmdBindIndexBuffer(cmd, indices_.handle(), 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, index_count_, 1, 0, 0, 0);
}

} // namespace brezel::rhi
