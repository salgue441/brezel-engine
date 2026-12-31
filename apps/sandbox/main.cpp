#include "brezel/core/log.hpp"
#include "brezel/platform/clock.hpp"
#include "brezel/platform/window.hpp"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <format>
#include <thread>

namespace {

constexpr unsigned kKeyEscape = 0x1B; // SDLK_ESCAPE

struct Handler {
    bool& running;
    bool verbose;

    void operator()(const brezel::event::CloseRequested&) const { running = false; }
    void operator()(const brezel::event::Resized& e) const { BREZEL_INFO("sandbox", "resized to {}x{}", e.width, e.height); }
    void operator()(const brezel::event::KeyDown& e) const {
        if (e.key == kKeyEscape) running = false;
        if (verbose && !e.repeat) BREZEL_INFO("sandbox", "key down {}", e.key);
    }
    void operator()(const brezel::event::KeyUp&) const {}
    void operator()(const brezel::event::MouseMove&) const {}
    void operator()(const brezel::event::MouseButton& e) const {
        if (verbose) BREZEL_INFO("sandbox", "mouse button {} {}", e.button, e.pressed ? "down" : "up");
    }
    void operator()(const brezel::event::MouseWheel&) const {}
};

} // namespace

int main(int argc, char** argv) {
    bool verbose = false;
    int max_frames = -1; // --frames N exits after N frames; used by CI smoke runs
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--verbose") == 0) verbose = true;
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = std::atoi(argv[++i]);
    }

    auto window = brezel::Window::create({.title = "Brezel sandbox", .width = 1280, .height = 720});
    if (!window) {
        BREZEL_ERROR("sandbox", "{}", window.error().message);
        return 1;
    }

    brezel::FrameClock clock;
    bool running = true;
    int frame = 0;
    double title_timer = 0.0;

    while (running) {
        const double dt = clock.tick();
        for (const auto& e : window->poll_events()) std::visit(Handler{running, verbose}, e);

        title_timer += dt;
        if (title_timer >= 0.5) {
            window->set_title(std::format("Brezel sandbox - {:.1f} ms", dt * 1000.0));
            title_timer = 0.0;
        }

        if (max_frames >= 0 && ++frame >= max_frames) running = false;

        // No renderer yet, so there is no vsync to pace the loop; yield instead of spinning a core.
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    BREZEL_INFO("sandbox", "bye after {:.2f}s", clock.total_seconds());
    return 0;
}
