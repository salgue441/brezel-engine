#include "brezel/core/log.hpp"
#include "brezel/platform/clock.hpp"
#include "brezel/platform/input.hpp"
#include "brezel/platform/window.hpp"
#include "brezel/rhi/context.hpp"
#include "brezel/rhi/swapchain.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <thread>

int main(int argc, char** argv) {
    bool verbose = false;
    int max_frames = -1; // --frames N exits after N frames; used by CI smoke runs
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--verbose") == 0) verbose = true;
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = std::atoi(argv[++i]);
    }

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

    auto swapchain = brezel::rhi::Swapchain::create(**gpu, *window);
    if (!swapchain) {
        BREZEL_ERROR("sandbox", "{}", swapchain.error().message);
        return 1;
    }

    brezel::FrameClock clock;
    brezel::InputState input;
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
        if (const auto target = (*swapchain)->begin_frame()) {
            const auto t = static_cast<float>(clock.total_seconds());
            (*swapchain)->clear(*target, {0.06f + 0.04f * std::sin(t), 0.08f, 0.14f + 0.06f * std::cos(t * 0.7f), 1.0f});
            (*swapchain)->end_frame();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }

    BREZEL_INFO("sandbox", "bye after {:.2f}s", clock.total_seconds());
    return 0;
}
