#pragma once

#include "brezel/rhi/swapchain.hpp"

#include <cstdint>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

// Saves a captured frame as a 32-bit BMP (top-down). Handles the two 8-bit swapchain layouts. Used by the demo apps
// for --screenshot.
inline bool write_bmp(const std::string& path, const brezel::rhi::CapturedFrame& frame) {
    const bool bgra = frame.format == VK_FORMAT_B8G8R8A8_SRGB || frame.format == VK_FORMAT_B8G8R8A8_UNORM;
    const bool rgba = frame.format == VK_FORMAT_R8G8B8A8_SRGB || frame.format == VK_FORMAT_R8G8B8A8_UNORM;
    if (!bgra && !rgba) return false;

    std::vector<std::uint8_t> pixels = frame.pixels;
    if (rgba)
        for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) std::swap(pixels[i], pixels[i + 2]);

    auto put32 = [](std::vector<std::uint8_t>& out, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
    };
    auto put16 = [](std::vector<std::uint8_t>& out, std::uint16_t v) {
        out.push_back(static_cast<std::uint8_t>(v & 0xFF));
        out.push_back(static_cast<std::uint8_t>(v >> 8));
    };

    std::vector<std::uint8_t> header = {'B', 'M'};
    put32(header, static_cast<std::uint32_t>(54 + pixels.size()));
    put32(header, 0);
    put32(header, 54);
    put32(header, 40);
    put32(header, frame.width);
    put32(header, static_cast<std::uint32_t>(-static_cast<std::int32_t>(frame.height))); // negative: top-down
    put16(header, 1);
    put16(header, 32);
    put32(header, 0);
    put32(header, static_cast<std::uint32_t>(pixels.size()));
    put32(header, 2835);
    put32(header, 2835);
    put32(header, 0);
    put32(header, 0);

    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    file.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    return static_cast<bool>(file);
}
