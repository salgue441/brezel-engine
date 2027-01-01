#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/math.hpp"
#include "brezel/core/types.hpp"
#include "brezel/rhi/resources.hpp"

#include <vector>

namespace brezel::rhi {

class Context;

struct Vertex {
    vec3 position;
    vec3 normal;
    vec2 uv;
};
static_assert(sizeof(Vertex) == 32, "Vertex is uploaded as raw bytes and described to the pipeline by offsets");

// Geometry in CPU memory. Triangles wind counter-clockwise when seen from the side the normal points to.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<u32> indices;
};

MeshData make_cube(float half_extent = 0.5f);
// A square in the XZ plane facing +Y, centred on the origin.
MeshData make_plane(float half_extent = 0.5f);

// Indexed geometry in device-local memory. Move-only; must be destroyed before the Context it came from.
class Mesh {
public:
    static Result<Mesh> create(const Context& context, const MeshData& data);

    // Binds the buffers and issues the indexed draw. The pipeline must already be bound.
    void draw(VkCommandBuffer cmd) const;

    u32 index_count() const { return index_count_; }

private:
    Buffer vertices_;
    Buffer indices_;
    u32 index_count_ = 0;
};

} // namespace brezel::rhi
