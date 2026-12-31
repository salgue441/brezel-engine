#include "brezel/platform/window.hpp"

#include "brezel/core/assert.hpp"
#include "brezel/core/log.hpp"

#include <SDL3/SDL.h>

#include <atomic>
#include <utility>

namespace brezel {

namespace {
std::atomic<int> g_live_windows{0};
} // namespace

Result<Window> Window::create(const WindowDesc& desc) {
    if (g_live_windows.load() == 0 && !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return fail(std::string("SDL_InitSubSystem(video) failed: ") + SDL_GetError());
    }

    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.resizable) flags |= SDL_WINDOW_RESIZABLE;

    SDL_Window* handle = SDL_CreateWindow(desc.title.c_str(), desc.width, desc.height, flags);
    if (!handle) {
        const std::string message = std::string("SDL_CreateWindow failed: ") + SDL_GetError();
        if (g_live_windows.load() == 0) SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return fail(message);
    }

    ++g_live_windows;
    BREZEL_INFO("platform", "window '{}' created ({}x{})", desc.title, desc.width, desc.height);
    return Window(handle);
}

Window::Window(Window&& other) noexcept : window_(std::exchange(other.window_, nullptr)) {}

Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        destroy();
        window_ = std::exchange(other.window_, nullptr);
    }
    return *this;
}

Window::~Window() { destroy(); }

void Window::destroy() {
    if (!window_) return;
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    if (--g_live_windows == 0) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

std::vector<Event> Window::poll_events() {
    std::vector<Event> out;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: out.emplace_back(event::CloseRequested{}); break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            out.emplace_back(event::Resized{e.window.data1, e.window.data2});
            break;
        case SDL_EVENT_KEY_DOWN: out.emplace_back(event::KeyDown{static_cast<u32>(e.key.key), e.key.repeat}); break;
        case SDL_EVENT_KEY_UP: out.emplace_back(event::KeyUp{static_cast<u32>(e.key.key)}); break;
        case SDL_EVENT_MOUSE_MOTION:
            out.emplace_back(event::MouseMove{e.motion.x, e.motion.y, e.motion.xrel, e.motion.yrel});
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            out.emplace_back(event::MouseButton{e.button.button, e.button.down});
            break;
        case SDL_EVENT_MOUSE_WHEEL: out.emplace_back(event::MouseWheel{e.wheel.x, e.wheel.y}); break;
        default: break;
        }
    }
    return out;
}

void Window::pixel_size(i32& width, i32& height) const {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    width = w;
    height = h;
}

float Window::content_scale() const { return SDL_GetWindowDisplayScale(window_); }

void Window::set_title(const std::string& title) { SDL_SetWindowTitle(window_, title.c_str()); }

} // namespace brezel
