#pragma once

// Vulkan Memory Allocator configured to use the entry points volk loads, so no Vulkan import library is needed.
// Define VMA_IMPLEMENTATION in exactly one translation unit before including this header.
#include <volk.h>

#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#include <vk_mem_alloc.h>
