#include "brezel/rhi/swapchain.hpp"

#include "brezel/core/log.hpp"
#include "brezel/platform/window.hpp"
#include "brezel/rhi/context.hpp"

#include <algorithm>
#include <format>

namespace brezel::rhi {

namespace {

constexpr u64 kTimeout = UINT64_MAX;

VkSurfaceFormatKHR pick_format(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    u32 count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data());
    // Prefer an sRGB target so shading can stay in linear space and the hardware encodes on write.
    for (const auto& f : formats)
        if (f.format == VK_FORMAT_B8G8R8A8_SRGB && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) return f;
    return formats.front();
}

VkPresentModeKHR pick_present_mode(VkPhysicalDevice gpu, VkSurfaceKHR surface, bool vsync) {
    if (vsync) return VK_PRESENT_MODE_FIFO_KHR; // the only mode every implementation must support
    u32 count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &count, nullptr);
    std::vector<VkPresentModeKHR> modes(count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &count, modes.data());
    for (const auto m : modes)
        if (m == VK_PRESENT_MODE_MAILBOX_KHR) return m;
    for (const auto m : modes)
        if (m == VK_PRESENT_MODE_IMMEDIATE_KHR) return m;
    return VK_PRESENT_MODE_FIFO_KHR;
}

void image_barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to,
                   VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                   VkAccessFlags2 dst_access, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) {
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask = src_stage;
    barrier.srcAccessMask = src_access;
    barrier.dstStageMask = dst_stage;
    barrier.dstAccessMask = dst_access;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.image = image;
    barrier.subresourceRange = {aspect, 0, 1, 0, 1};

    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace

Result<std::unique_ptr<Swapchain>> Swapchain::create(const Context& context, const Window& window, bool vsync) {
    std::unique_ptr<Swapchain> sc(new Swapchain(context, window, vsync));
    const VkDevice device = context.device();

    for (auto& slot : sc->frames_) {
        VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool_info.queueFamilyIndex = context.graphics_family();
        if (vkCreateCommandPool(device, &pool_info, nullptr, &slot.pool) != VK_SUCCESS)
            return fail("vkCreateCommandPool failed");

        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = slot.pool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &alloc, &slot.cmd) != VK_SUCCESS)
            return fail("vkAllocateCommandBuffers failed");

        VkSemaphoreCreateInfo sem_info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (vkCreateSemaphore(device, &sem_info, nullptr, &slot.image_available) != VK_SUCCESS)
            return fail("vkCreateSemaphore failed");

        VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT; // first wait must not block
        if (vkCreateFence(device, &fence_info, nullptr, &slot.in_flight) != VK_SUCCESS)
            return fail("vkCreateFence failed");
    }

    if (auto built = sc->build(VK_NULL_HANDLE); !built) return std::unexpected(built.error());
    return sc;
}

Result<void> Swapchain::build(VkSwapchainKHR old) {
    const VkPhysicalDevice gpu = context_.physical_device();
    const VkSurfaceKHR surface = context_.surface();
    const VkDevice device = context_.device();

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps);

    i32 w = 0, h = 0;
    window_.pixel_size(w, h);
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) { // the surface leaves the size to us
        extent.width = std::clamp(static_cast<u32>(w), caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp(static_cast<u32>(h), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) return fail("zero-sized surface"); // minimised

    const VkSurfaceFormatKHR surface_format = pick_format(gpu, surface);

    u32 image_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0) image_count = std::min(image_count, caps.maxImageCount);

    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = surface;
    info.minImageCount = image_count;
    info.imageFormat = surface_format.format;
    info.imageColorSpace = surface_format.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    can_capture_ = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (can_capture_) info.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = pick_present_mode(gpu, surface, vsync_);
    info.clipped = VK_TRUE;
    info.oldSwapchain = old;

    VkSwapchainKHR created = VK_NULL_HANDLE;
    if (const VkResult r = vkCreateSwapchainKHR(device, &info, nullptr, &created); r != VK_SUCCESS)
        return fail(std::format("vkCreateSwapchainKHR failed ({})", static_cast<int>(r)));

    destroy_images();
    if (old != VK_NULL_HANDLE) vkDestroySwapchainKHR(device, old, nullptr);

    swapchain_ = created;
    format_ = surface_format.format;
    extent_ = extent;

    u32 count = 0;
    vkGetSwapchainImagesKHR(device, swapchain_, &count, nullptr);
    images_.resize(count);
    vkGetSwapchainImagesKHR(device, swapchain_, &count, images_.data());

    views_.resize(count);
    render_finished_.resize(count);
    for (u32 i = 0; i < count; ++i) {
        VkImageViewCreateInfo view_info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view_info.image = images_[i];
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = format_;
        view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(device, &view_info, nullptr, &views_[i]) != VK_SUCCESS)
            return fail("vkCreateImageView failed");

        VkSemaphoreCreateInfo sem_info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (vkCreateSemaphore(device, &sem_info, nullptr, &render_finished_[i]) != VK_SUCCESS)
            return fail("vkCreateSemaphore failed");
    }

    auto depth = Image::create(context_, {.width = extent_.width,
                                          .height = extent_.height,
                                          .format = kDepthFormat,
                                          .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                          .aspect = VK_IMAGE_ASPECT_DEPTH_BIT});
    if (!depth) return std::unexpected(depth.error());
    depth_ = std::move(*depth);

    BREZEL_INFO("rhi", "swapchain {}x{}, {} images, present mode {}", extent_.width, extent_.height, count,
                static_cast<int>(info.presentMode));
    return {};
}

void Swapchain::destroy_images() {
    const VkDevice device = context_.device();
    for (const auto s : render_finished_) vkDestroySemaphore(device, s, nullptr);
    for (const auto v : views_) vkDestroyImageView(device, v, nullptr);
    render_finished_.clear();
    views_.clear();
    images_.clear();
    depth_ = Image{};
}

void Swapchain::recreate() {
    const VkDevice device = context_.device();
    vkDeviceWaitIdle(device);
    const VkSwapchainKHR old = swapchain_;
    swapchain_ = VK_NULL_HANDLE;
    if (auto built = build(old); !built && swapchain_ == VK_NULL_HANDLE) {
        // Minimised (zero extent) or creation failed before the old swapchain was retired: drop it and retry next frame.
        destroy_images();
        if (old != VK_NULL_HANDLE) vkDestroySwapchainKHR(device, old, nullptr);
    }
}

std::optional<FrameTarget> Swapchain::begin_frame() {
    const VkDevice device = context_.device();

    if (swapchain_ == VK_NULL_HANDLE) {
        recreate();
        if (swapchain_ == VK_NULL_HANDLE) return std::nullopt;
    }

    FrameSlot& slot = frames_[frame_index_];
    vkWaitForFences(device, 1, &slot.in_flight, VK_TRUE, kTimeout);

    const VkResult acquired =
        vkAcquireNextImageKHR(device, swapchain_, kTimeout, slot.image_available, VK_NULL_HANDLE, &image_index_);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        recreate();
        return std::nullopt;
    }
    if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) return std::nullopt;

    // Only reset the fence once we know work will be submitted, otherwise the next wait would never return.
    vkResetFences(device, 1, &slot.in_flight);
    vkResetCommandPool(device, slot.pool, 0);

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(slot.cmd, &begin);

    image_barrier(slot.cmd, images_[image_index_], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

    constexpr VkPipelineStageFlags2 depth_stages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    image_barrier(slot.cmd, depth_.handle(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                  depth_stages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, depth_stages,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                  VK_IMAGE_ASPECT_DEPTH_BIT);

    frame_open_ = true;
    FrameTarget target;
    target.cmd = slot.cmd;
    target.image = images_[image_index_];
    target.view = views_[image_index_];
    target.depth_view = depth_.view();
    target.extent = extent_;
    target.format = format_;
    target.depth_format = kDepthFormat;
    return target;
}

void Swapchain::begin_rendering(const FrameTarget& target, const std::array<float, 4>& rgba) const {
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = target.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{rgba[0], rgba[1], rgba[2], rgba[3]}};

    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = target.depth_view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; // nothing reads the depth buffer after the frame
    depth.clearValue.depthStencil = {0.0f, 0}; // reversed Z: far is 0

    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, target.extent};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(target.cmd, &rendering);

    const VkViewport viewport{0.0f, 0.0f, static_cast<float>(target.extent.width),
                              static_cast<float>(target.extent.height), 0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, target.extent};
    vkCmdSetViewport(target.cmd, 0, 1, &viewport);
    vkCmdSetScissor(target.cmd, 0, 1, &scissor);
}

void Swapchain::end_rendering(const FrameTarget& target) const { vkCmdEndRendering(target.cmd); }

void Swapchain::begin_overlay(const FrameTarget& target) const {
    // The scene pass wrote this image as a colour attachment; the overlay reads it back (blending) and writes again.
    VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(target.cmd, &dep);

    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = target.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, target.extent};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    vkCmdBeginRendering(target.cmd, &rendering);

    const VkViewport viewport{0.0f, 0.0f, static_cast<float>(target.extent.width),
                              static_cast<float>(target.extent.height), 0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, target.extent};
    vkCmdSetViewport(target.cmd, 0, 1, &viewport);
    vkCmdSetScissor(target.cmd, 0, 1, &scissor);
}

void Swapchain::end_frame() {
    if (!frame_open_) return;
    frame_open_ = false;

    FrameSlot& slot = frames_[frame_index_];

    // A capture copies the finished image to a CPU-visible buffer before it goes to the presentation engine.
    Buffer capture_buffer;
    const bool capturing = capture_requested_ && can_capture_;
    capture_requested_ = false;
    if (capturing) {
        auto buffer = Buffer::create(context_, {u64{extent_.width} * extent_.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                MemoryUsage::readback});
        if (buffer) {
            capture_buffer = std::move(*buffer);
            image_barrier(slot.cmd, images_[image_index_], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                          VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {extent_.width, extent_.height, 1};
            vkCmdCopyImageToBuffer(slot.cmd, images_[image_index_], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   capture_buffer.handle(), 1, &region);
            image_barrier(slot.cmd, images_[image_index_], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COPY_BIT,
                          VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_NONE, 0);
        } else {
            BREZEL_ERROR("rhi", "capture skipped: {}", buffer.error().message);
        }
    }
    if (!capture_buffer) {
        image_barrier(slot.cmd, images_[image_index_], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_NONE, 0);
    }
    vkEndCommandBuffer(slot.cmd);

    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = slot.image_available;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = render_finished_[image_index_];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

    VkCommandBufferSubmitInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cmd.commandBuffer = slot.cmd;

    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmd;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signal;
    vkQueueSubmit2(context_.graphics_queue(), 1, &submit, slot.in_flight);

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &render_finished_[image_index_];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain_;
    present.pImageIndices = &image_index_;
    const VkResult presented = vkQueuePresentKHR(context_.graphics_queue(), &present);
    const VkExtent2D captured_extent = extent_;
    const VkFormat captured_format = format_;
    if (capture_buffer) {
        vkWaitForFences(context_.device(), 1, &slot.in_flight, VK_TRUE, kTimeout); // the copy has finished once this returns
        CapturedFrame frame;
        frame.width = captured_extent.width;
        frame.height = captured_extent.height;
        frame.format = captured_format;
        frame.pixels.assign(static_cast<const u8*>(capture_buffer.mapped()),
                            static_cast<const u8*>(capture_buffer.mapped()) + capture_buffer.size());
        captured_ = std::move(frame);
    }

    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) recreate();

    frame_index_ = (frame_index_ + 1) % kFramesInFlight;
}

std::optional<CapturedFrame> Swapchain::take_capture() {
    std::optional<CapturedFrame> out;
    out.swap(captured_);
    return out;
}

Swapchain::~Swapchain() {
    const VkDevice device = context_.device();
    vkDeviceWaitIdle(device);
    destroy_images();
    if (swapchain_ != VK_NULL_HANDLE) vkDestroySwapchainKHR(device, swapchain_, nullptr);
    for (auto& slot : frames_) {
        vkDestroyFence(device, slot.in_flight, nullptr);
        vkDestroySemaphore(device, slot.image_available, nullptr);
        vkDestroyCommandPool(device, slot.pool, nullptr); // frees the command buffer with it
    }
}

} // namespace brezel::rhi
