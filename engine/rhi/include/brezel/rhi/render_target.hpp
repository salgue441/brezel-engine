#pragma once

#include "brezel/core/error.hpp"
#include "brezel/rhi/resources.hpp"

#include <volk.h>

#include <array>

namespace brezel::rhi {

// An offscreen colour and depth pair to render the scene into, for showing inside a UI panel. Colour is sRGB and can be
// sampled afterwards; depth follows the engine's reversed-Z convention (cleared to 0).
class RenderTarget {
public:
    static constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_SRGB;

    static Result<RenderTarget> create(const Context& context, u32 width, u32 height);

    // Records the transition to attachment layouts, clears, starts dynamic rendering and sets viewport and scissor.
    // Whatever the target held before is discarded.
    void begin(VkCommandBuffer cmd, const std::array<float, 4>& rgba);
    // Ends rendering and moves the colour image to a layout a fragment shader can sample.
    void end(VkCommandBuffer cmd);

    VkImageView color_view() const { return color_.view(); }
    VkImage color_image() const { return color_.handle(); }
    VkFormat color_format() const { return color_.format(); }
    VkExtent2D extent() const { return color_.extent(); }

private:
    Image color_;
    Image depth_;
};

} // namespace brezel::rhi
