#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"
#include "brezel/rhi/resources.hpp"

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

// What a frame hands to the caller: a command buffer already recording, and the images to draw into.
// Both images are in their attachment layouts; end_frame() moves the colour image to present.
struct FrameTarget {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageView depth_view = VK_NULL_HANDLE;
    VkExtent2D extent{};
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
};

// A copy of the presented frame's pixels, as stored in the swapchain format (B8G8R8A8 on most systems).
struct CapturedFrame {
    u32 width = 0;
    u32 height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    std::vector<u8> pixels;
};

// Swapchain plus the per-frame synchronisation for a double-buffered render loop (two frames in flight), and the
// depth buffer that goes with it. Recreates itself when the window is resized or the surface goes out of date.
class Swapchain {
public:
    static constexpr u32 kFramesInFlight = 2;
    // Depth uses reversed Z (see perspective_reverse_z): clear to 0, compare GREATER.
    static constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;

    static Result<std::unique_ptr<Swapchain>> create(const Context& context, const Window& window, bool vsync = true);

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;
    ~Swapchain();

    // Waits for the frame slot, acquires an image and starts recording. Returns nullopt when nothing can be drawn
    // this frame (window minimised, or the swapchain was just rebuilt); skip rendering and call again next frame.
    std::optional<FrameTarget> begin_frame();

    // Starts a render pass over the whole frame: clears colour to `rgba` and depth to 0 (far), and sets the viewport
    // and scissor to the full extent. Draw between this and end_rendering().
    void begin_rendering(const FrameTarget& target, const std::array<float, 4>& rgba) const;
    void end_rendering(const FrameTarget& target) const;

    // A second pass over the same frame for UI: keeps what is already drawn, has no depth buffer. Call after
    // end_rendering() of the scene pass; finish with end_rendering().
    void begin_overlay(const FrameTarget& target) const;

    // Records the transition to present, submits and presents. Must follow a successful begin_frame().
    void end_frame();

    // Asks for the next presented frame to be copied back to the CPU; read it with take_capture() afterwards.
    void request_capture() { capture_requested_ = true; }
    std::optional<CapturedFrame> take_capture();

    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }
    u32 image_count() const { return static_cast<u32>(images_.size()); }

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
    bool can_capture_ = false;
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> render_finished_; // one per image: presentation may still hold it after the frame slot is reused
    Image depth_;

    std::array<FrameSlot, kFramesInFlight> frames_{};
    u32 frame_index_ = 0;
    u32 image_index_ = 0;
    bool frame_open_ = false;

    bool capture_requested_ = false;
    std::optional<CapturedFrame> captured_;
};

} // namespace brezel::rhi
