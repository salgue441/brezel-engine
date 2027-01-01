#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"

#include <volk.h>

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace brezel {
class Window;
}

namespace brezel::rhi {

class Context;

// What a frame hands to the caller: a command buffer already recording, and the image to draw into.
// The image is in VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; end_frame() moves it to present.
struct FrameTarget {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkExtent2D extent{};
    VkFormat format = VK_FORMAT_UNDEFINED;
};

// Swapchain plus the per-frame synchronisation for a double-buffered render loop (two frames in flight).
// Recreates itself when the window is resized or the surface goes out of date.
class Swapchain {
public:
    static constexpr u32 kFramesInFlight = 2;

    static Result<std::unique_ptr<Swapchain>> create(const Context& context, const Window& window, bool vsync = true);

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;
    ~Swapchain();

    // Waits for the frame slot, acquires an image and starts recording. Returns nullopt when nothing can be drawn
    // this frame (window minimised, or the swapchain was just rebuilt); skip rendering and call again next frame.
    std::optional<FrameTarget> begin_frame();

    // Records the transition to present, submits and presents. Must follow a successful begin_frame().
    void end_frame();

    // Clears the current frame's image. Convenience for a renderer that has nothing to draw yet.
    void clear(const FrameTarget& target, const std::array<float, 4>& rgba) const;

    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }

private:
    Swapchain(const Context& context, const Window& window, bool vsync)
        : context_(context), window_(window), vsync_(vsync) {}

    Result<void> build(VkSwapchainKHR old);
    void destroy_images();
    void recreate();

    struct FrameSlot {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkSemaphore image_available = VK_NULL_HANDLE;
        VkFence in_flight = VK_NULL_HANDLE;
    };

    const Context& context_;
    const Window& window_;
    bool vsync_;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> render_finished_; // one per image: presentation may still hold it after the frame slot is reused

    std::array<FrameSlot, kFramesInFlight> frames_{};
    u32 frame_index_ = 0;
    u32 image_index_ = 0;
    bool frame_open_ = false;
};

} // namespace brezel::rhi
