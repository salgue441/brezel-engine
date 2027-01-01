#pragma once

#include "brezel/core/error.hpp"
#include "brezel/rhi/swapchain.hpp"
#include "brezel/ui/frame_history.hpp"
#include "brezel/ui/theme.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace brezel {
class Window;
namespace rhi {
class Context;
}
} // namespace brezel

namespace brezel::ui {

// Where panels go on the very first run, before there is a saved layout. Entries are window ids such as "###hierarchy"
// (the part after ### in a window title). Windows in one list become tabs, and the first is the tab shown. Anything not
// listed floats until the user docks it.
struct DefaultLayout {
    std::vector<std::string> left;
    std::vector<std::string> right;
    std::vector<std::string> bottom;
    std::vector<std::string> centre;
    float side_fraction = 0.2f;   // width of the left and right columns, as a share of the window
    float bottom_fraction = 0.25f; // height of the bottom row
};

struct UiDesc {
    std::filesystem::path font_dir;     // contains Inter.ttf and Phosphor.ttf; missing fonts fall back to ImGui's default
    std::filesystem::path layout_file = "brezel_ui.ini"; // where dock layout and window positions are remembered
    Theme theme;
    DefaultLayout default_layout; // applied only when layout_file does not exist yet
};

// The editor UI: Dear ImGui (docking) behind our own interface, with our theme and fonts. Editor code talks to this
// class and the functions below, not to ImGui directly (docs/ui.md). Must be destroyed before the Swapchain and Context.
class Ui {
public:
    static Result<std::unique_ptr<Ui>> create(Window& window, const rhi::Context& context, const rhi::Swapchain& swapchain,
                                              const UiDesc& desc);
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;
    ~Ui();

    // Starts a UI frame and a full-window dock space whose centre stays transparent so the 3D view shows through.
    void begin_frame();
    // Finishes the UI frame and draws it. Call between Swapchain::begin_overlay() and end_rendering().
    void render(const rhi::FrameTarget& target);

    // True when the UI wants the input, so the 3D view should ignore it this frame.
    bool wants_mouse() const;
    bool wants_keyboard() const;
    bool wants_text_input() const; // a text field is being edited: letters and digits belong to it

    // Brings a panel's tab to the front, by its window id (for example "###performance").
    void focus_window(const std::string& id);

    // Shows a GPU image inside a panel. The image must be in SHADER_READ_ONLY_OPTIMAL whenever the UI is drawn.
    // Before an image is destroyed, remove its texture after the GPU has finished with it (wait for idle).
    using TextureId = u64;
    TextureId add_texture(VkImageView view);
    void remove_texture(TextureId id);

private:
    Ui() = default;

    VkDevice device_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE; // linear, clamped: shared by every texture
    std::string layout_file_; // ImGui keeps the pointer, so it must live as long as the context
    DefaultLayout default_layout_;
    bool apply_default_layout_ = false; // no saved layout existed at start-up
    VkFormat color_format_ = VK_FORMAT_UNDEFINED;
    Window* window_ = nullptr;
    bool backends_ready_ = false;
};

// Switches to the fixed-width font (JetBrains Mono) until the matching pop. `scale` is relative to the normal size.
void push_monospace_font(float scale = 0.93f);
void pop_monospace_font();

// Panels. Each draws one dockable window and must be called between begin_frame() and render().
void show_performance_panel(const FrameHistory& history, std::string_view gpu_name);

} // namespace brezel::ui
