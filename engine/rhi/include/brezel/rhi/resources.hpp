#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"

#include <volk.h>

#include <functional>
#include <span>

struct VmaAllocation_T;

namespace brezel::rhi {

class Context;

enum class MemoryUsage : u8 {
    gpu_only, // device-local; fill it through a staging upload
    upload,   // CPU-writable, persistently mapped (staging buffers, per-frame constants)
    readback, // CPU-readable, persistently mapped
};

struct BufferDesc {
    u64 size = 0;
    VkBufferUsageFlags usage = 0;
    MemoryUsage memory = MemoryUsage::gpu_only;
};

// A VkBuffer and its memory. Move-only; must be destroyed before the Context it came from.
class Buffer {
public:
    static Result<Buffer> create(const Context& context, const BufferDesc& desc);

    Buffer() = default;
    Buffer(Buffer&& other) noexcept { swap(other); }
    Buffer& operator=(Buffer&& other) noexcept {
        Buffer tmp(std::move(other));
        swap(tmp);
        return *this;
    }
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    ~Buffer();

    VkBuffer handle() const { return buffer_; }
    u64 size() const { return size_; }
    // Non-null only for upload and readback memory.
    void* mapped() const { return mapped_; }
    explicit operator bool() const { return buffer_ != VK_NULL_HANDLE; }

private:
    void swap(Buffer& other) noexcept;

    const Context* context_ = nullptr;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VmaAllocation_T* allocation_ = nullptr;
    u64 size_ = 0;
    void* mapped_ = nullptr;
};

struct ImageDesc {
    u32 width = 1;
    u32 height = 1;
    u32 mip_levels = 1;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
};

// A 2D device-local VkImage with a full-range view. Created in UNDEFINED layout.
class Image {
public:
    static Result<Image> create(const Context& context, const ImageDesc& desc);

    Image() = default;
    Image(Image&& other) noexcept { swap(other); }
    Image& operator=(Image&& other) noexcept {
        Image tmp(std::move(other));
        swap(tmp);
        return *this;
    }
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    ~Image();

    VkImage handle() const { return image_; }
    VkImageView view() const { return view_; }
    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }
    explicit operator bool() const { return image_ != VK_NULL_HANDLE; }

private:
    void swap(Image& other) noexcept;

    const Context* context_ = nullptr;
    VkImage image_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VmaAllocation_T* allocation_ = nullptr;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
};

// Records into a one-shot command buffer, submits it and blocks until the GPU finishes. For loading and setup,
// never for per-frame work.
Result<void> immediate_submit(const Context& context, const std::function<void(VkCommandBuffer)>& record);

// Creates a device-local buffer holding `data` (TRANSFER_DST is added to `usage`), filled through a staging buffer.
Result<Buffer> create_buffer_with_data(const Context& context, std::span<const std::byte> data, VkBufferUsageFlags usage);

// Copies a device-local buffer back to the CPU. Blocks until the GPU finishes; meant for tests and tools.
Result<void> read_back(const Context& context, const Buffer& source, std::span<std::byte> out);

} // namespace brezel::rhi
