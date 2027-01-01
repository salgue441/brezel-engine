#include "brezel/core/log.hpp"
#include "brezel/platform/clock.hpp"
#include "brezel/platform/input.hpp"
#include "brezel/platform/window.hpp"
#include "brezel/core/math.hpp"
#include "brezel/rhi/context.hpp"
#include "brezel/rhi/mesh.hpp"
#include "brezel/rhi/pipeline.hpp"
#include "brezel/rhi/resources.hpp"
#include "brezel/rhi/shader.hpp"
#include "brezel/rhi/swapchain.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <thread>
#include <utility>
#include <vector>

// Compiles the sample shaders, then edits a copy on disk to prove hot reload replaces the module, and that a broken
// edit keeps the last good one.
static bool shader_selftest(const brezel::rhi::Context& gpu) {
    namespace fs = std::filesystem;
    using brezel::rhi::ShaderStage;

    for (const auto& [entry, stage] : {std::pair{"vs_main", ShaderStage::vertex}, std::pair{"ps_main", ShaderStage::fragment}}) {
        auto shader = brezel::rhi::HotShader::create(gpu, {fs::path(BREZEL_SHADER_DIR) / "triangle.hlsl", entry, stage});
        if (!shader) {
            BREZEL_ERROR("selftest", "{}", shader.error().message);
            return false;
        }
    }

    const fs::path copy = fs::temp_directory_path() / "brezel_hot.hlsl";
    fs::copy_file(fs::path(BREZEL_SHADER_DIR) / "triangle.hlsl", copy, fs::copy_options::overwrite_existing);
    auto hot = brezel::rhi::HotShader::create(gpu, {copy, "ps_main", ShaderStage::fragment});
    if (!hot) {
        BREZEL_ERROR("selftest", "{}", hot.error().message);
        return false;
    }

    auto rewrite = [&](const std::string& find, const std::string& replace) {
        std::ifstream in(copy);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        text.replace(text.find(find), find.size(), replace);
        std::ofstream(copy) << text;
        fs::last_write_time(copy, fs::last_write_time(copy) + std::chrono::seconds(2)); // mtime granularity
    };

    rewrite("float4(input.color, 1.0)", "float4(input.color * 0.5, 1.0)");
    if (!hot->reload_if_changed() || hot->version() != 2) {
        BREZEL_ERROR("selftest", "hot reload did not pick up a valid edit");
        return false;
    }

    const VkShaderModule good = hot->handle();
    rewrite("input.color * 0.5", "input.colour_typo");
    if (hot->reload_if_changed() || hot->handle() != good || hot->version() != 2) {
        BREZEL_ERROR("selftest", "a broken edit replaced the working shader");
        return false;
    }

    fs::remove(copy);
    BREZEL_INFO("selftest", "shaders compile, hot reload ok, broken edit rejected");
    return true;
}

// Round-trips data through a device-local buffer and creates an image; proves the allocator path on real hardware.
static bool rhi_selftest(const brezel::rhi::Context& gpu) {
    std::vector<std::byte> data(64 * 1024);
    for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<std::byte>((i * 31 + 7) & 0xFF);

    auto buffer = brezel::rhi::create_buffer_with_data(gpu, data, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!buffer) {
        BREZEL_ERROR("selftest", "upload failed: {}", buffer.error().message);
        return false;
    }

    std::vector<std::byte> back(data.size());
    if (auto r = brezel::rhi::read_back(gpu, *buffer, back); !r) {
        BREZEL_ERROR("selftest", "read back failed: {}", r.error().message);
        return false;
    }
    if (std::memcmp(data.data(), back.data(), data.size()) != 0) {
        BREZEL_ERROR("selftest", "buffer round trip returned different bytes");
        return false;
    }

    auto image = brezel::rhi::Image::create(gpu, {.width = 256, .height = 256, .mip_levels = 4});
    if (!image) {
        BREZEL_ERROR("selftest", "image failed: {}", image.error().message);
        return false;
    }

    BREZEL_INFO("selftest", "buffer round trip of {} bytes ok, {}x{} image ok", data.size(), image->extent().width,
                image->extent().height);
    return shader_selftest(gpu);
}

// Must match `Push` in assets/shaders/mesh.hlsl.
struct ScenePush {
    brezel::mat4 mvp;
    brezel::vec4 color;
    brezel::vec4 light_object;
};
static_assert(sizeof(ScenePush) <= 128, "Vulkan only guarantees 128 bytes of push constants");

// Saves a captured frame as a 32-bit BMP (top-down). Handles the two 8-bit swapchain layouts.
static bool write_bmp(const std::string& path, const brezel::rhi::CapturedFrame& frame) {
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

int main(int argc, char** argv) {
    bool verbose = false;
    bool selftest = false;
    std::string screenshot_path; // --screenshot FILE.bmp saves the last frame
    int max_frames = -1;         // --frames N exits after N frames; used by CI smoke runs
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--verbose") == 0) verbose = true;
        if (std::strcmp(argv[i], "--rhi-selftest") == 0) selftest = true;
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = std::atoi(argv[++i]);
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) screenshot_path = argv[++i];
    }
    // A screenshot is taken on the last frame, so it needs a frame limit.
    if (!screenshot_path.empty() && max_frames < 0) max_frames = 30;

    auto window = brezel::Window::create({.title = "Brezel sandbox", .width = 1280, .height = 720, .vulkan = true});
    if (!window) {
        BREZEL_ERROR("sandbox", "{}", window.error().message);
        return 1;
    }

    auto gpu = brezel::rhi::Context::create(*window);
    if (!gpu) {
        BREZEL_ERROR("sandbox", "{}", gpu.error().message);
        return 1;
    }

    if (selftest && !rhi_selftest(**gpu)) return 1;

    auto swapchain = brezel::rhi::Swapchain::create(**gpu, *window);
    if (!swapchain) {
        BREZEL_ERROR("sandbox", "{}", swapchain.error().message);
        return 1;
    }

    using namespace brezel;
    const rhi::Context& context = **gpu;
    rhi::Swapchain& swap = **swapchain;

    const auto shader_file = std::filesystem::path(BREZEL_SHADER_DIR) / "mesh.hlsl";
    auto vs = rhi::HotShader::create(context, {shader_file, "vs_main", rhi::ShaderStage::vertex});
    auto ps = rhi::HotShader::create(context, {shader_file, "ps_main", rhi::ShaderStage::fragment});
    if (!vs || !ps) {
        BREZEL_ERROR("sandbox", "{}", (!vs ? vs : ps).error().message);
        return 1;
    }

    auto build_pipeline = [&] {
        return rhi::GraphicsPipeline::create(context, {.vertex = vs->handle(),
                                                       .fragment = ps->handle(),
                                                       .color_format = swap.format(),
                                                       .depth_format = rhi::Swapchain::kDepthFormat,
                                                       .push_constant_bytes = sizeof(ScenePush)});
    };
    auto pipeline = build_pipeline();
    auto cube = rhi::Mesh::create(context, rhi::make_cube(0.5f));
    auto ground = rhi::Mesh::create(context, rhi::make_plane(6.0f));
    if (!pipeline || !cube || !ground) {
        BREZEL_ERROR("sandbox", "scene setup failed: {}",
                     (!pipeline ? pipeline.error() : !cube ? cube.error() : ground.error()).message);
        return 1;
    }

    FrameClock clock;
    InputState input;
    bool running = true;
    int frame = 0;
    double title_timer = 0.0;

    while (running) {
        const double dt = clock.tick();

        input.begin_frame();
        for (const auto& e : window->poll_events()) {
            if (std::holds_alternative<brezel::event::CloseRequested>(e)) running = false;
            if (const auto* resized = std::get_if<brezel::event::Resized>(&e))
                BREZEL_INFO("sandbox", "resized to {}x{}", resized->width, resized->height);
            brezel::apply(input, e);
        }

        if (input.pressed(brezel::Key::Escape)) running = false;
        if (verbose && input.pressed(brezel::MouseButton::Left))
            BREZEL_INFO("sandbox", "click at {:.0f}, {:.0f}", input.mouse_x(), input.mouse_y());

        title_timer += dt;
        if (title_timer >= 0.5) {
            window->set_title(std::format("Brezel sandbox - {:.1f} ms", dt * 1000.0));
            title_timer = 0.0;
        }

        if (max_frames >= 0 && ++frame >= max_frames) running = false;

        // Presentation paces the loop (vsync); a minimised window has nothing to present, so yield instead.
        const bool vs_reloaded = vs->reload_if_changed();
        const bool ps_reloaded = ps->reload_if_changed();
        if (vs_reloaded || ps_reloaded) {
            if (auto rebuilt = build_pipeline()) pipeline = std::move(rebuilt);
            else BREZEL_ERROR("sandbox", "{}", rebuilt.error().message);
        }

        if (const auto target = swap.begin_frame()) {
            const auto t = static_cast<float>(clock.total_seconds());
            const float aspect = static_cast<float>(target->extent.width) / static_cast<float>(target->extent.height);
            const mat4 view_projection =
                perspective_reverse_z(glm::radians(60.0f), aspect, 0.1f, 100.0f) *
                glm::lookAt(vec3(3.2f, 2.6f, 4.2f), vec3(0.0f, 0.5f, 0.0f), vec3(0.0f, 1.0f, 0.0f));
            const vec3 light = glm::normalize(vec3(0.5f, 0.8f, 0.3f));

            // Uniform scale and rotation only, so the light can be rotated into object space on the CPU.
            auto draw = [&](const rhi::Mesh& mesh, vec3 position, float scale, float angle, vec3 color) {
                const mat4 rotation = glm::rotate(mat4(1.0f), angle, vec3(0.0f, 1.0f, 0.0f));
                const mat4 model = glm::translate(mat4(1.0f), position) * rotation * glm::scale(mat4(1.0f), vec3(scale));
                ScenePush push;
                push.mvp = view_projection * model;
                push.color = vec4(color, 1.0f);
                push.light_object = vec4(glm::transpose(mat3(rotation)) * light, 0.0f);
                pipeline->push_constants(target->cmd, &push, sizeof(push));
                mesh.draw(target->cmd);
            };

            swap.begin_rendering(*target, {0.01f, 0.014f, 0.025f, 1.0f});
            pipeline->bind(target->cmd);
            // Drawn near to far-ish on purpose mixed up: the depth buffer, not the order, decides what is visible.
            draw(*cube, vec3(1.1f, 0.35f, 0.5f), 0.7f, -t * 0.5f, vec3(0.9f, 0.55f, 0.2f));
            draw(*ground, vec3(0.0f), 1.0f, 0.0f, vec3(0.16f, 0.2f, 0.3f));
            draw(*cube, vec3(0.0f, 0.5f, 0.0f), 1.0f, t * 0.8f, vec3(0.3f, 0.65f, 0.95f));
            swap.end_rendering(*target);

            if (!screenshot_path.empty() && max_frames >= 0 && frame >= max_frames) swap.request_capture();
            swap.end_frame();
            if (auto shot = swap.take_capture()) {
                if (write_bmp(screenshot_path, *shot)) BREZEL_INFO("sandbox", "saved {}", screenshot_path);
                else BREZEL_ERROR("sandbox", "could not write {}", screenshot_path);
            }
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }

    BREZEL_INFO("sandbox", "bye after {:.2f}s", clock.total_seconds());
    return 0;
}
