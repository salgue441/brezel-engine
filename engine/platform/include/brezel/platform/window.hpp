#pragma once

#include "brezel/core/error.hpp"
#include "brezel/core/types.hpp"
#include "brezel/platform/input.hpp"

#include <memory>
#include <string>
#include <variant>
#include <vector>

struct SDL_Window;

namespace brezel {

struct WindowDesc {
    std::string title = "Brezel";
    i32 width = 1280;
    i32 height = 720;
    bool resizable = true;
    bool vulkan = false; // create the window able to host a Vulkan surface
};

namespace event {
struct CloseRequested {};
struct Resized {
    i32 width; // pixels, not logical points
    i32 height;
};
struct KeyDown {
    Key key;
    bool repeat;
};
struct KeyUp {
    Key key;
};
struct MouseMove {
    float x, y;
    float dx, dy;
};
struct MouseButtonChange {
    MouseButton button;
    bool pressed;
};
struct MouseWheel {
    float x, y;
};
} // namespace event

using Event = std::variant<event::CloseRequested, event::Resized, event::KeyDown, event::KeyUp, event::MouseMove,
                           event::MouseButtonChange, event::MouseWheel>;

// Feeds one event into the polled input state (events that carry no input, like resize, are ignored).
void apply(InputState& input, const Event& event);

// An OS window. Creating the first one initialises the video subsystem; the last one to be destroyed shuts it down.
class Window {
public:
    static Result<Window> create(const WindowDesc& desc);

    Window(Window&&) noexcept;
    Window& operator=(Window&&) noexcept;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ~Window();

    // Drains the OS event queue. Events for any window are returned; with one window that is all of them.
    std::vector<Event> poll_events();

    // Called with every raw SDL_Event (as an opaque pointer) before it is translated, so a UI layer can see input the
    // engine's own event type does not carry (text input, IME, touch). Pass nullptr to remove.
    using RawEventHook = void (*)(const void* sdl_event, void* user);
    void set_raw_event_hook(RawEventHook hook, void* user) {
        raw_hook_ = hook;
        raw_hook_user_ = user;
    }

    // Size of the drawable area in pixels (differs from logical size on high-DPI displays).
    void pixel_size(i32& width, i32& height) const;
    float content_scale() const;

    // Hides and captures the cursor so mouse motion keeps coming as deltas (for camera look).
    void set_relative_mouse(bool enabled);

    void set_title(const std::string& title);

    // Vulkan support. Handles cross this API as opaque integers so the platform module needs no Vulkan headers.
    // Instance extensions the windowing system needs; only valid for a window created with vulkan = true.
    std::vector<const char*> vulkan_instance_extensions() const;
    Result<u64> create_vulkan_surface(void* vk_instance) const;
    void destroy_vulkan_surface(void* vk_instance, u64 vk_surface) const;
    SDL_Window* native() const { return window_; }

private:
    explicit Window(SDL_Window* window) : window_(window) {}
    void destroy();

    SDL_Window* window_ = nullptr;
    RawEventHook raw_hook_ = nullptr;
    void* raw_hook_user_ = nullptr;
};

} // namespace brezel
