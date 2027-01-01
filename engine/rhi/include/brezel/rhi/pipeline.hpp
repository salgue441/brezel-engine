#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"

#include <volk.h>

namespace brezel::rhi {

class Context;

struct GraphicsPipelineDesc {
    VkShaderModule vertex = VK_NULL_HANDLE;
    VkShaderModule fragment = VK_NULL_HANDLE;
    const char* vertex_entry = "vs_main";
    const char* fragment_entry = "ps_main";
    VkFormat color_format = VK_FORMAT_UNDEFINED;
    VkFormat depth_format = VK_FORMAT_UNDEFINED; // undefined: no depth attachment
    bool mesh_vertices = true;                   // read rhi::Vertex from vertex buffer binding 0
    VkCullModeFlags cull_mode = VK_CULL_MODE_BACK_BIT;
    bool depth_test = true; // reversed Z: passes when the new depth is greater
    u32 push_constant_bytes = 0; // visible to the vertex and fragment stages
};

// A graphics pipeline for dynamic rendering, with dynamic viewport and scissor, plus its layout.
// Move-only; must be destroyed before the Context it came from. Rebuild it when a hot-reloaded shader changes.
class GraphicsPipeline {
public:
    static Result<GraphicsPipeline> create(const Context& context, const GraphicsPipelineDesc& desc);

    GraphicsPipeline() = default;
    GraphicsPipeline(GraphicsPipeline&& other) noexcept { swap(other); }
    GraphicsPipeline& operator=(GraphicsPipeline&& other) noexcept {
        GraphicsPipeline tmp(std::move(other));
        swap(tmp);
        return *this;
    }
    GraphicsPipeline(const GraphicsPipeline&) = delete;
    GraphicsPipeline& operator=(const GraphicsPipeline&) = delete;
    ~GraphicsPipeline();

    VkPipeline handle() const { return pipeline_; }
    VkPipelineLayout layout() const { return layout_; }

    void bind(VkCommandBuffer cmd) const { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_); }
    void push_constants(VkCommandBuffer cmd, const void* data, u32 bytes) const {
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, bytes, data);
    }

private:
    void swap(GraphicsPipeline& other) noexcept;

    const Context* context_ = nullptr;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
};

} // namespace brezel::rhi
