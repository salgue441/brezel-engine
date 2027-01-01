#include "brezel/rhi/context.hpp"

#include "brezel/core/log.hpp"
#include "brezel/platform/window.hpp"

#define VMA_IMPLEMENTATION
#include "vma.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <optional>
#include <vector>

namespace brezel::rhi {

namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

bool has_layer(const char* name) {
    u32 count = 0;
    vkEnumerateInstanceLayerProperties(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());
    return std::ranges::any_of(layers, [&](const VkLayerProperties& l) { return std::strcmp(l.layerName, name) == 0; });
}

bool has_instance_extension(const char* name) {
    u32 count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> props(count);
    vkEnumerateInstanceExtensionProperties(nullptr, &count, props.data());
    return std::ranges::any_of(props, [&](const VkExtensionProperties& p) { return std::strcmp(p.extensionName, name) == 0; });
}

bool has_device_extension(VkPhysicalDevice device, const char* name) {
    u32 count = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> props(count);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, props.data());
    return std::ranges::any_of(props, [&](const VkExtensionProperties& p) { return std::strcmp(p.extensionName, name) == 0; });
}

VKAPI_ATTR VkBool32 VKAPI_CALL on_debug_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                VkDebugUtilsMessageTypeFlagsEXT /*types*/,
                                                const VkDebugUtilsMessengerCallbackDataEXT* data, void* /*user*/) {
    const LogLevel level = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)     ? LogLevel::error
                           : (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) ? LogLevel::warn
                                                                                          : LogLevel::trace;
    log(level, "vulkan", "{}", data->pMessage);
    return VK_FALSE; // never abort the call that triggered the message
}

VkDebugUtilsMessengerCreateInfoEXT messenger_info() {
    VkDebugUtilsMessengerCreateInfoEXT info{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    info.pfnUserCallback = on_debug_message;
    return info;
}

struct Features {
    VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFeatures2 base{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};

    Features() {
        v12.pNext = &v13;
        base.pNext = &v12;
    }
    // Copying would leave the pNext chain pointing into the source object.
    Features(const Features&) = delete;
    Features& operator=(const Features&) = delete;

    bool bindless() const {
        return v12.descriptorIndexing && v12.runtimeDescriptorArray && v12.descriptorBindingPartiallyBound &&
               v12.shaderSampledImageArrayNonUniformIndexing && v12.descriptorBindingSampledImageUpdateAfterBind;
    }
};

struct Candidate {
    VkPhysicalDevice device = VK_NULL_HANDLE;
    u32 graphics_family = 0;
    int score = 0;
};

// Returns a usable candidate or nullopt, explaining why not through `reason`.
std::optional<Candidate> evaluate(VkPhysicalDevice device, VkSurfaceKHR surface, std::string& reason) {
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);
    const std::string name = props.deviceName;

    if (props.apiVersion < VK_API_VERSION_1_3) {
        reason = name + ": Vulkan 1.3 not supported";
        return std::nullopt;
    }
    if (!has_device_extension(device, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
        reason = name + ": no swapchain support";
        return std::nullopt;
    }

    Features features;
    vkGetPhysicalDeviceFeatures2(device, &features.base);
    if (!features.v13.dynamicRendering || !features.v13.synchronization2 || !features.v12.timelineSemaphore) {
        reason = name + ": missing dynamic rendering, synchronization2 or timeline semaphores";
        return std::nullopt;
    }

    u32 family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, nullptr);
    std::vector<VkQueueFamilyProperties> families(family_count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, families.data());

    for (u32 i = 0; i < family_count; ++i) {
        VkBool32 present = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present);
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
            Candidate c;
            c.device = device;
            c.graphics_family = i;
            c.score = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : 0) + (features.bindless() ? 100 : 0);
            return c;
        }
    }
    reason = name + ": no queue family with graphics and present";
    return std::nullopt;
}

} // namespace

Result<std::unique_ptr<Context>> Context::create(const Window& window, const ContextDesc& desc) {
    if (volkInitialize() != VK_SUCCESS) return fail("no Vulkan loader found (is a Vulkan driver installed?)");

    std::unique_ptr<Context> ctx(new Context(window));

    // --- instance
    std::vector<const char*> extensions = window.vulkan_instance_extensions();
    if (extensions.empty()) return fail("the window system reported no Vulkan instance extensions (was the window created with vulkan = true?)");

    std::vector<const char*> layers;
    const bool want_validation = desc.validation && has_layer(kValidationLayer) && has_instance_extension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (want_validation) {
        layers.push_back(kValidationLayer);
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    } else if (desc.validation) {
        BREZEL_WARN("rhi", "validation requested but {} is not installed; running without it", kValidationLayer);
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Brezel";
    app.pEngineName = "Brezel";
    app.apiVersion = VK_API_VERSION_1_3;

    VkDebugUtilsMessengerCreateInfoEXT debug_info = messenger_info();
    VkInstanceCreateInfo instance_info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instance_info.pApplicationInfo = &app;
    instance_info.enabledLayerCount = static_cast<u32>(layers.size());
    instance_info.ppEnabledLayerNames = layers.data();
    instance_info.enabledExtensionCount = static_cast<u32>(extensions.size());
    instance_info.ppEnabledExtensionNames = extensions.data();
    if (want_validation) instance_info.pNext = &debug_info; // also covers vkCreateInstance / vkDestroyInstance

    if (const VkResult r = vkCreateInstance(&instance_info, nullptr, &ctx->instance_); r != VK_SUCCESS)
        return fail(std::format("vkCreateInstance failed ({})", static_cast<int>(r)));
    volkLoadInstance(ctx->instance_);
    ctx->info_.validation_enabled = want_validation;

    if (want_validation) vkCreateDebugUtilsMessengerEXT(ctx->instance_, &debug_info, nullptr, &ctx->messenger_);

    // --- surface
    auto surface = window.create_vulkan_surface(ctx->instance_);
    if (!surface) return fail(surface.error().message);
    ctx->surface_ = reinterpret_cast<VkSurfaceKHR>(*surface);

    // --- physical device
    u32 device_count = 0;
    vkEnumeratePhysicalDevices(ctx->instance_, &device_count, nullptr);
    if (device_count == 0) return fail("no Vulkan physical devices found");
    std::vector<VkPhysicalDevice> devices(device_count);
    vkEnumeratePhysicalDevices(ctx->instance_, &device_count, devices.data());

    std::optional<Candidate> best;
    std::string why_not;
    for (VkPhysicalDevice d : devices) {
        std::string reason;
        if (auto c = evaluate(d, ctx->surface_, reason)) {
            if (!best || c->score > best->score) best = c;
        } else {
            why_not += (why_not.empty() ? "" : "; ") + reason;
        }
    }
    if (!best) return fail("no suitable GPU: " + why_not);

    ctx->physical_device_ = best->device;
    ctx->graphics_family_ = best->graphics_family;

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(ctx->physical_device_, &props);
    ctx->info_.name = props.deviceName;
    ctx->info_.api_version = props.apiVersion;
    ctx->info_.discrete = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;

    // --- logical device: enable what the engine requires, plus bindless support when the GPU has it
    Features supported;
    vkGetPhysicalDeviceFeatures2(ctx->physical_device_, &supported.base);
    ctx->info_.bindless = supported.bindless();

    Features enabled;
    enabled.v13.dynamicRendering = VK_TRUE;
    enabled.v13.synchronization2 = VK_TRUE;
    enabled.v12.timelineSemaphore = VK_TRUE;
    enabled.v12.bufferDeviceAddress = supported.v12.bufferDeviceAddress;
    if (ctx->info_.bindless) {
        enabled.v12.descriptorIndexing = VK_TRUE;
        enabled.v12.runtimeDescriptorArray = VK_TRUE;
        enabled.v12.descriptorBindingPartiallyBound = VK_TRUE;
        enabled.v12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
        enabled.v12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
    }

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue_info.queueFamilyIndex = ctx->graphics_family_;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;

    const std::array device_extensions = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    device_info.pNext = &enabled.base;
    device_info.queueCreateInfoCount = 1;
    device_info.pQueueCreateInfos = &queue_info;
    device_info.enabledExtensionCount = static_cast<u32>(device_extensions.size());
    device_info.ppEnabledExtensionNames = device_extensions.data();

    if (const VkResult r = vkCreateDevice(ctx->physical_device_, &device_info, nullptr, &ctx->device_); r != VK_SUCCESS)
        return fail(std::format("vkCreateDevice failed ({})", static_cast<int>(r)));
    volkLoadDevice(ctx->device_);
    vkGetDeviceQueue(ctx->device_, ctx->graphics_family_, 0, &ctx->graphics_queue_);

    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo allocator_info{};
    allocator_info.physicalDevice = ctx->physical_device_;
    allocator_info.device = ctx->device_;
    allocator_info.instance = ctx->instance_;
    allocator_info.vulkanApiVersion = VK_API_VERSION_1_3;
    allocator_info.pVulkanFunctions = &functions;
    VmaAllocator allocator = nullptr;
    if (const VkResult r = vmaCreateAllocator(&allocator_info, &allocator); r != VK_SUCCESS)
        return fail(std::format("vmaCreateAllocator failed ({})", static_cast<int>(r)));
    ctx->allocator_ = allocator;

    BREZEL_INFO("rhi", "GPU: {} (Vulkan {}.{}.{}, {}, bindless {}, validation {})", ctx->info_.name,
                VK_API_VERSION_MAJOR(props.apiVersion), VK_API_VERSION_MINOR(props.apiVersion),
                VK_API_VERSION_PATCH(props.apiVersion), ctx->info_.discrete ? "discrete" : "integrated",
                ctx->info_.bindless ? "yes" : "no", ctx->info_.validation_enabled ? "on" : "off");
    return ctx;
}

Context::~Context() {
    if (device_) {
        vkDeviceWaitIdle(device_);
        if (allocator_) vmaDestroyAllocator(static_cast<VmaAllocator>(allocator_));
        vkDestroyDevice(device_, nullptr);
    }
    if (surface_) window_.destroy_vulkan_surface(instance_, reinterpret_cast<u64>(surface_));
    if (messenger_) vkDestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
    if (instance_) vkDestroyInstance(instance_, nullptr);
}

} // namespace brezel::rhi
