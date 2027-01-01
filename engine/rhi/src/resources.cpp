#include "brezel/rhi/resources.hpp"

#include "brezel/rhi/context.hpp"

#include "vma.hpp"

#include <cstring>
#include <format>
#include <utility>

namespace brezel::rhi {

namespace {

VmaAllocator allocator_of(const Context& context) { return static_cast<VmaAllocator>(context.allocator()); }

} // namespace

Result<Buffer> Buffer::create(const Context& context, const BufferDesc& desc) {
    if (desc.size == 0) return fail("buffer size must be non-zero");

    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = desc.size;
    info.usage = desc.usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo alloc{};
    switch (desc.memory) {
    case MemoryUsage::gpu_only:
        alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        break;
    case MemoryUsage::upload:
        alloc.usage = VMA_MEMORY_USAGE_AUTO;
        alloc.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        break;
    case MemoryUsage::readback:
        alloc.usage = VMA_MEMORY_USAGE_AUTO;
        alloc.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        break;
    }

    Buffer buffer;
    VmaAllocationInfo out{};
    if (const VkResult r =
            vmaCreateBuffer(allocator_of(context), &info, &alloc, &buffer.buffer_, &buffer.allocation_, &out);
        r != VK_SUCCESS)
        return fail(std::format("vmaCreateBuffer failed ({}) for {} bytes", static_cast<int>(r), desc.size));

    buffer.context_ = &context;
    buffer.size_ = desc.size;
    buffer.mapped_ = out.pMappedData;
    return buffer;
}

void Buffer::swap(Buffer& other) noexcept {
    std::swap(context_, other.context_);
    std::swap(buffer_, other.buffer_);
    std::swap(allocation_, other.allocation_);
    std::swap(size_, other.size_);
    std::swap(mapped_, other.mapped_);
}

Buffer::~Buffer() {
    if (buffer_) vmaDestroyBuffer(allocator_of(*context_), buffer_, allocation_);
}

Result<Image> Image::create(const Context& context, const ImageDesc& desc) {
    if (desc.width == 0 || desc.height == 0) return fail("image extent must be non-zero");

    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = desc.format;
    info.extent = {desc.width, desc.height, 1};
    info.mipLevels = desc.mip_levels;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = desc.usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    Image image;
    if (const VkResult r = vmaCreateImage(allocator_of(context), &info, &alloc, &image.image_, &image.allocation_, nullptr);
        r != VK_SUCCESS)
        return fail(std::format("vmaCreateImage failed ({}) for {}x{}", static_cast<int>(r), desc.width, desc.height));
    image.context_ = &context;

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image.image_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = desc.format;
    view.subresourceRange = {desc.aspect, 0, desc.mip_levels, 0, 1};
    if (vkCreateImageView(context.device(), &view, nullptr, &image.view_) != VK_SUCCESS)
        return fail("vkCreateImageView failed"); // `image` cleans up the VkImage on return

    image.format_ = desc.format;
    image.extent_ = {desc.width, desc.height};
    return image;
}

void Image::swap(Image& other) noexcept {
    std::swap(context_, other.context_);
    std::swap(image_, other.image_);
    std::swap(view_, other.view_);
    std::swap(allocation_, other.allocation_);
    std::swap(format_, other.format_);
    std::swap(extent_, other.extent_);
}

Image::~Image() {
    if (!image_) return;
    if (view_) vkDestroyImageView(context_->device(), view_, nullptr);
    vmaDestroyImage(allocator_of(*context_), image_, allocation_);
}

Result<void> immediate_submit(const Context& context, const std::function<void(VkCommandBuffer)>& record) {
    const VkDevice device = context.device();

    VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = context.graphics_family();
    VkCommandPool pool = VK_NULL_HANDLE;
    if (vkCreateCommandPool(device, &pool_info, nullptr, &pool) != VK_SUCCESS) return fail("vkCreateCommandPool failed");

    Result<void> result;
    VkFence fence = VK_NULL_HANDLE;
    do {
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = pool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers(device, &alloc, &cmd) != VK_SUCCESS) {
            result = fail("vkAllocateCommandBuffers failed");
            break;
        }

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        record(cmd);
        vkEndCommandBuffer(cmd);

        VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        if (vkCreateFence(device, &fence_info, nullptr, &fence) != VK_SUCCESS) {
            result = fail("vkCreateFence failed");
            break;
        }

        VkCommandBufferSubmitInfo cmd_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        cmd_info.commandBuffer = cmd;
        VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &cmd_info;
        if (vkQueueSubmit2(context.graphics_queue(), 1, &submit, fence) != VK_SUCCESS) {
            result = fail("vkQueueSubmit2 failed");
            break;
        }
        vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    } while (false);

    if (fence) vkDestroyFence(device, fence, nullptr);
    vkDestroyCommandPool(device, pool, nullptr);
    return result;
}

Result<Buffer> create_buffer_with_data(const Context& context, std::span<const std::byte> data, VkBufferUsageFlags usage) {
    auto staging = Buffer::create(context, {data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, MemoryUsage::upload});
    if (!staging) return std::unexpected(staging.error());
    std::memcpy(staging->mapped(), data.data(), data.size());

    auto target = Buffer::create(context, {data.size(), usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, MemoryUsage::gpu_only});
    if (!target) return std::unexpected(target.error());

    const VkBuffer src = staging->handle();
    const VkBuffer dst = target->handle();
    const u64 size = data.size();
    if (auto done = immediate_submit(context,
                                     [&](VkCommandBuffer cmd) {
                                         const VkBufferCopy region{0, 0, size};
                                         vkCmdCopyBuffer(cmd, src, dst, 1, &region);
                                     });
        !done)
        return std::unexpected(done.error());
    return target;
}

Result<void> read_back(const Context& context, const Buffer& source, std::span<std::byte> out) {
    if (out.size() > source.size()) return fail("read_back destination is larger than the source buffer");

    auto staging = Buffer::create(context, {out.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, MemoryUsage::readback});
    if (!staging) return std::unexpected(staging.error());

    const VkBuffer src = source.handle();
    const VkBuffer dst = staging->handle();
    const u64 size = out.size();
    if (auto done = immediate_submit(context,
                                     [&](VkCommandBuffer cmd) {
                                         const VkBufferCopy region{0, 0, size};
                                         vkCmdCopyBuffer(cmd, src, dst, 1, &region);
                                     });
        !done)
        return done;
    std::memcpy(out.data(), staging->mapped(), out.size());
    return {};
}

} // namespace brezel::rhi
