#include "brezel/platform/window.hpp"

#include "brezel/core/assert.hpp"
#include "brezel/core/log.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <atomic>
#include <utility>

namespace brezel {

namespace {
std::atomic<int> g_live_windows{0};

Key translate_key(SDL_Keycode code) {
    const auto offset = [&](SDL_Keycode first, Key base) {
        return static_cast<Key>(static_cast<u16>(base) + static_cast<u16>(code - first));
    };
    if (code >= SDLK_A && code <= SDLK_Z) return offset(SDLK_A, Key::A);
    if (code >= SDLK_0 && code <= SDLK_9) return offset(SDLK_0, Key::Num0);
    if (code >= SDLK_F1 && code <= SDLK_F12) return offset(SDLK_F1, Key::F1); // F1..F12 scancodes are contiguous
    switch (code) {
    case SDLK_SPACE: return Key::Space;
    case SDLK_RETURN: return Key::Enter;
    case SDLK_ESCAPE: return Key::Escape;
    case SDLK_TAB: return Key::Tab;
    case SDLK_BACKSPACE: return Key::Backspace;
    case SDLK_LEFT: return Key::Left;
    case SDLK_RIGHT: return Key::Right;
    case SDLK_UP: return Key::Up;
    case SDLK_DOWN: return Key::Down;
    case SDLK_LSHIFT: return Key::LeftShift;
    case SDLK_RSHIFT: return Key::RightShift;
    case SDLK_LCTRL: return Key::LeftCtrl;
    case SDLK_RCTRL: return Key::RightCtrl;
    case SDLK_LALT: return Key::LeftAlt;
    case SDLK_RALT: return Key::RightAlt;
    default: return Key::Unknown;
    }
}

MouseButton translate_button(u8 button) {
    return button >= 1 && button < static_cast<u8>(MouseButton::Count) ? static_cast<MouseButton>(button)
                                                                        : MouseButton::Count;
}
} // namespace

void apply(InputState& input, const Event& event) {
    struct Visitor {
        InputState& input;
        void operator()(const event::KeyDown& e) const { input.on_key_down(e.key, e.repeat); }
        void operator()(const event::KeyUp& e) const { input.on_key_up(e.key); }
        void operator()(const event::MouseMove& e) const { input.on_mouse_move(e.x, e.y, e.dx, e.dy); }
        void operator()(const event::MouseButtonChange& e) const { input.on_mouse_button(e.button, e.pressed); }
        void operator()(const event::MouseWheel& e) const { input.on_mouse_wheel(e.x, e.y); }
        void operator()(const event::CloseRequested&) const {}
        void operator()(const event::Resized&) const {}
    };
    std::visit(Visitor{input}, event);
}

Result<Window> Window::create(const WindowDesc& desc) {
    if (g_live_windows.load() == 0 && !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return fail(std::string("SDL_InitSubSystem(video) failed: ") + SDL_GetError());
    }

    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (desc.vulkan) flags |= SDL_WINDOW_VULKAN;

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

Window::Window(Window&& other) noexcept
    : window_(std::exchange(other.window_, nullptr)),
      raw_hook_(std::exchange(other.raw_hook_, nullptr)),
      raw_hook_user_(std::exchange(other.raw_hook_user_, nullptr)) {}

Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        destroy();
        window_ = std::exchange(other.window_, nullptr);
        raw_hook_ = std::exchange(other.raw_hook_, nullptr);
        raw_hook_user_ = std::exchange(other.raw_hook_user_, nullptr);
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
        if (raw_hook_) raw_hook_(&e, raw_hook_user_);
        switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: out.emplace_back(event::CloseRequested{}); break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            out.emplace_back(event::Resized{e.window.data1, e.window.data2});
            break;
        case SDL_EVENT_KEY_DOWN: out.emplace_back(event::KeyDown{translate_key(e.key.key), e.key.repeat}); break;
        case SDL_EVENT_KEY_UP: out.emplace_back(event::KeyUp{translate_key(e.key.key)}); break;
        case SDL_EVENT_MOUSE_MOTION:
            out.emplace_back(event::MouseMove{e.motion.x, e.motion.y, e.motion.xrel, e.motion.yrel});
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            out.emplace_back(event::MouseButtonChange{translate_button(e.button.button), e.button.down});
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

void Window::set_relative_mouse(bool enabled) { SDL_SetWindowRelativeMouseMode(window_, enabled); }

std::vector<const char*> Window::vulkan_instance_extensions() const {
    Uint32 count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!names) return {};
    return {names, names + count};
}

Result<u64> Window::create_vulkan_surface(void* vk_instance) const {
    static_assert(sizeof(VkSurfaceKHR) == sizeof(u64), "Vulkan surface handles are assumed to be 64-bit");
    VkSurfaceKHR surface{};
    if (!SDL_Vulkan_CreateSurface(window_, static_cast<VkInstance>(vk_instance), nullptr, &surface)) {
        return fail(std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
    }
    return reinterpret_cast<u64>(surface);
}

void Window::destroy_vulkan_surface(void* vk_instance, u64 vk_surface) const {
    SDL_Vulkan_DestroySurface(static_cast<VkInstance>(vk_instance), reinterpret_cast<VkSurfaceKHR>(vk_surface),
                              nullptr);
}

} // namespace brezel
