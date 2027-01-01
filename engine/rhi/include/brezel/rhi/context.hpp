#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"

#include <volk.h>

#include <memory>
#include <string>

namespace brezel {
class Window;
}

namespace brezel::rhi {

struct ContextDesc {
    bool validation = true; // used only if the validation layer is installed; otherwise silently off
};

struct DeviceInfo {
    std::string name;
    u32 api_version = 0;
    bool discrete = false;
    bool validation_enabled = false;
    bool bindless = false; // descriptor indexing features needed for a bindless texture table are available
};

// Owns the Vulkan instance, the window surface, the chosen physical device and the logical device with one
// graphics+present queue. Requires Vulkan 1.3 with dynamic rendering, synchronization2 and timeline semaphores.
class Context {
public:
    static Result<std::unique_ptr<Context>> create(const Window& window, const ContextDesc& desc = {});

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    ~Context();

    VkInstance instance() const { return instance_; }
    VkSurfaceKHR surface() const { return surface_; }
    VkPhysicalDevice physical_device() const { return physical_device_; }
    VkDevice device() const { return device_; }
    VkQueue graphics_queue() const { return graphics_queue_; }
    u32 graphics_family() const { return graphics_family_; }
    const DeviceInfo& info() const { return info_; }
    // The VmaAllocator, type-erased so this header needs no allocator include. Used by resources.cpp.
    void* allocator() const { return allocator_; }

private:
    Context(const Window& window) : window_(window) {}

    const Window& window_;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphics_queue_ = VK_NULL_HANDLE;
    void* allocator_ = nullptr;
    u32 graphics_family_ = 0;
    DeviceInfo info_;
};

} // namespace brezel::rhi
