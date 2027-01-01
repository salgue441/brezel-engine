#include "brezel/assets/gltf.hpp"
#include "brezel/core/log.hpp"
#include "brezel/core/math.hpp"
#include "brezel/editor/editor.hpp"
#include "brezel/editor/panels.hpp"
#include "brezel/platform/clock.hpp"
#include "brezel/platform/input.hpp"
#include "brezel/platform/window.hpp"
#include "brezel/rhi/context.hpp"
#include "brezel/rhi/mesh.hpp"
#include "brezel/rhi/pipeline.hpp"
#include "brezel/rhi/render_target.hpp"
#include "brezel/rhi/shader.hpp"
#include "brezel/rhi/swapchain.hpp"
#include "brezel/scene/fly_camera.hpp"
#include "brezel/ui/icons.hpp"
#include "brezel/ui/ui.hpp"

#include "common/bmp.hpp"
#include "scene_setup.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

using namespace brezel;

// Must match `Push` in assets/shaders/mesh.hlsl.
struct ScenePush {
    mat4 mvp;
    vec4 color;
    vec4 light_object;
};
static_assert(sizeof(ScenePush) <= 128, "Vulkan only guarantees 128 bytes of push constants");

// A built-in mesh: one GPU mesh and base colour per primitive (Suzanne has more than one).
using MeshParts = std::vector<std::pair<rhi::Mesh, vec4>>;

constexpr u32 kMaxViewportSide = 8192;

} // namespace

int main(int argc, char** argv) {
    using namespace brezel;

    std::string screenshot_path;
    std::string scene_to_open;
    std::string select_name; // --select NAME starts with that entity selected (handy for screenshots)
    std::string focus_window; // --focus performance brings that panel's tab to the front
    std::string gizmo_mode;   // --mode translate|rotate|scale starts with that gizmo
    std::vector<std::string> startup_commands; // --run "COMMAND", repeatable: console commands to run once at start-up
    int max_frames = -1;                       // --frames N exits after N frames; used by smoke runs
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--run") == 0 && i + 1 < argc) startup_commands.emplace_back(argv[++i]);
        else if (std::strcmp(argv[i], "--focus") == 0 && i + 1 < argc) focus_window = argv[++i];
        else if (std::strcmp(argv[i], "--mode") == 0 && i + 1 < argc) gizmo_mode = argv[++i];
        else if (std::strcmp(argv[i], "--select") == 0 && i + 1 < argc) select_name = argv[++i];
        else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) screenshot_path = argv[++i];
        else if (std::strcmp(argv[i], "--scene") == 0 && i + 1 < argc) scene_to_open = argv[++i];
    }
    if (!screenshot_path.empty() && max_frames < 0) max_frames = 30;

    // The console needs to exist before anything logs, so it is the first thing the editor owns.
    editor::Editor editor(make_components());

    auto window = Window::create({.title = "Brezel editor", .width = 1600, .height = 900, .vulkan = true});
    if (!window) {
        BREZEL_ERROR("editor", "{}", window.error().message);
        return 1;
    }
    auto gpu = rhi::Context::create(*window);
    if (!gpu) {
        BREZEL_ERROR("editor", "{}", gpu.error().message);
        return 1;
    }
    const rhi::Context& context = **gpu;
    auto swapchain = rhi::Swapchain::create(context, *window);
    if (!swapchain) {
        BREZEL_ERROR("editor", "{}", swapchain.error().message);
        return 1;
    }
    rhi::Swapchain& swap = **swapchain;

    const std::filesystem::path asset_dir = BREZEL_ASSET_DIR;

    ui::UiDesc ui_desc;
    ui_desc.font_dir = asset_dir / "fonts";
    ui_desc.layout_file = "brezel_editor.ini";
    ui_desc.default_layout.left = {"###hierarchy"};
    ui_desc.default_layout.right = {"###inspector", "###performance"};
    ui_desc.default_layout.bottom = {"###console"};
    ui_desc.default_layout.centre = {"###viewport"};
    ui_desc.default_layout.side_fraction = 0.21f;
    ui_desc.default_layout.bottom_fraction = 0.3f;
    auto ui_result = ui::Ui::create(*window, context, swap, ui_desc);
    if (!ui_result) {
        BREZEL_ERROR("editor", "{}", ui_result.error().message);
        return 1;
    }
    ui::Ui& ui = **ui_result;

    // Shaders and meshes.
    const auto shader_file = std::filesystem::path(BREZEL_SHADER_DIR) / "mesh.hlsl";
    auto vs = rhi::HotShader::create(context, {shader_file, "vs_main", rhi::ShaderStage::vertex});
    auto ps = rhi::HotShader::create(context, {shader_file, "ps_main", rhi::ShaderStage::fragment});
    if (!vs || !ps) {
        BREZEL_ERROR("editor", "{}", (!vs ? vs : ps).error().message);
        return 1;
    }
    auto build_pipeline = [&] {
        return rhi::GraphicsPipeline::create(context, {.vertex = vs->handle(),
                                                       .fragment = ps->handle(),
                                                       .color_format = rhi::RenderTarget::kColorFormat,
                                                       .depth_format = rhi::Swapchain::kDepthFormat,
                                                       .push_constant_bytes = sizeof(ScenePush)});
    };
    auto pipeline = build_pipeline();
    if (!pipeline) {
        BREZEL_ERROR("editor", "{}", pipeline.error().message);
        return 1;
    }

    std::unordered_map<std::string, MeshParts> meshes;
    auto add_builtin = [&](const char* name, const rhi::MeshData& data) {
        auto mesh = rhi::Mesh::create(context, data);
        if (!mesh) {
            BREZEL_ERROR("editor", "{}", mesh.error().message);
            return false;
        }
        meshes[name].emplace_back(std::move(*mesh), vec4(1.0f));
        return true;
    };
    if (!add_builtin("cube", rhi::make_cube(0.5f)) || !add_builtin("plane", rhi::make_plane(6.0f))) return 1;

    auto suzanne = load_gltf(asset_dir / "models" / "suzanne" / "Suzanne.gltf");
    if (!suzanne) {
        BREZEL_ERROR("editor", "{}", suzanne.error().message);
        return 1;
    }
    for (const auto& primitive : suzanne->primitives) {
        auto mesh = rhi::Mesh::create(context, primitive.mesh);
        if (!mesh) {
            BREZEL_ERROR("editor", "{}", mesh.error().message);
            return 1;
        }
        meshes["suzanne"].emplace_back(std::move(*mesh), primitive.base_color);
    }

    // The scene renders into its own image, which the viewport panel shows.
    editor::ViewportState viewport;
    viewport.width = 1280;
    viewport.height = 720;
    std::optional<rhi::RenderTarget> offscreen;
    auto rebuild_target = [&](u32 width, u32 height) {
        width = std::clamp(width, 1u, kMaxViewportSide);
        height = std::clamp(height, 1u, kMaxViewportSide);
        vkDeviceWaitIdle(context.device()); // the last frame may still be reading the old image
        if (viewport.texture != 0) ui.remove_texture(viewport.texture);
        viewport.texture = 0;
        offscreen.reset();
        auto target = rhi::RenderTarget::create(context, width, height);
        if (!target) {
            BREZEL_ERROR("editor", "{}", target.error().message);
            return false;
        }
        offscreen = std::move(*target);
        viewport.texture = ui.add_texture(offscreen->color_view());
        return true;
    };
    if (!rebuild_target(viewport.width, viewport.height)) return 1;

    // Scene: a file from the command line, or the demo scene.
    if (!scene_to_open.empty()) {
        editor.scene_path = scene_to_open;
        if (!editor.load_scene()) populate_demo_scene(editor.world);
    } else {
        populate_demo_scene(editor.world);
    }

    if (!select_name.empty()) {
        for (const Entity e : editor.world.registry().view<Name>())
            if (editor.world.get<Name>(e).value == select_name) editor.selected = e;
        if (!editor.has_selection()) BREZEL_WARN("editor", "--select: no entity named '{}'", select_name);
    }

    for (const auto& command : startup_commands) editor.run_command(command);
    if (gizmo_mode == "rotate") viewport.mode = editor::GizmoMode::rotate;
    else if (gizmo_mode == "scale") viewport.mode = editor::GizmoMode::scale;

    FlyCamera camera;
    camera.position = vec3(3.2f, 2.6f, 4.2f);
    const vec3 to_scene = vec3(0.0f, 0.6f, 0.0f) - camera.position;
    camera.yaw = std::atan2(to_scene.x, -to_scene.z);
    camera.pitch = std::asin(to_scene.y / glm::length(to_scene));

    ui::FrameHistory frame_history;
    const InputState no_input;
    FrameClock clock;
    InputState input;
    bool running = true;
    bool looking = false;
    int frame = 0;
    int ticks = 0;

    BREZEL_INFO("editor", "ready on {}", context.info().name);

    while (running) {
        const double dt = clock.tick();

        input.begin_frame();
        for (const auto& e : window->poll_events()) {
            if (std::holds_alternative<event::CloseRequested>(e)) running = false;
            apply(input, e);
        }

        // Hold the right mouse button over the viewport to fly; the cursor is captured while you do.
        const bool want_look = input.down(MouseButton::Right) && (looking || viewport.hovered);
        if (want_look != looking) {
            looking = want_look;
            window->set_relative_mouse(looking);
        }
        camera.update(looking ? input : no_input, static_cast<float>(dt), looking);
        if (++ticks > 2) frame_history.push(static_cast<float>(dt * 1000.0)); // the first ticks are not real frames

        if (!focus_window.empty() && frame == 10) ui.focus_window("###" + focus_window);
        if (max_frames >= 0 && ++frame >= max_frames) running = false;

        const bool vs_reloaded = vs->reload_if_changed();
        const bool ps_reloaded = ps->reload_if_changed();
        if (vs_reloaded || ps_reloaded) {
            if (auto rebuilt = build_pipeline()) pipeline = std::move(rebuilt);
            else BREZEL_ERROR("editor", "{}", rebuilt.error().message);
        }

        // The panel asked for a different size last frame: rebuild the image before anything uses it.
        const VkExtent2D have = offscreen->extent();
        const u32 want_w = std::clamp(viewport.width, 1u, kMaxViewportSide);
        const u32 want_h = std::clamp(viewport.height, 1u, kMaxViewportSide);
        if ((want_w != have.width || want_h != have.height) && !looking && !rebuild_target(want_w, want_h)) return 1;

        const auto target = swap.begin_frame();
        if (!target) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16)); // minimised: nothing to present
            continue;
        }

        // Undo and redo run before any panel draws, so panels never hold entities the restore just replaced.
        if (!ui.wants_text_input() && input.down(Key::LeftCtrl)) {
            if (input.pressed(Key::Z)) editor.undo();
            else if (input.pressed(Key::Y)) editor.redo();
        }
        editor.tick(dt, input.down(MouseButton::Left));

        ui.begin_frame();
        editor::draw_menu_bar(editor);
        editor::draw_hierarchy(editor);
        editor::draw_inspector(editor);
        ui::show_performance_panel(frame_history, context.info().name);
        editor::draw_console(editor);
        {
            const VkExtent2D image = offscreen->extent();
            const float image_aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
            const mat4 projection = camera.projection(image_aspect);
            viewport.has_camera = true;
            viewport.view_projection = projection * camera.view();
            viewport.camera_position = camera.position;
            viewport.focal = std::fabs(projection[1][1]);
        }
        editor::draw_viewport(editor, viewport);

        // Scene pass, into the viewport image.
        {
            const VkExtent2D size = offscreen->extent();
            const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
            const mat4 view_projection = camera.projection(aspect) * camera.view();
            const vec3 light = glm::normalize(vec3(0.5f, 0.8f, 0.3f));

            offscreen->begin(target->cmd, {0.01f, 0.014f, 0.025f, 1.0f});
            pipeline->bind(target->cmd);
            auto& registry = editor.world.registry();
            for (const Entity entity : registry.view<MeshRenderer>()) {
                const auto& renderer = registry.get<MeshRenderer>(entity);
                const auto found = meshes.find(renderer.mesh);
                const MeshParts& parts = found != meshes.end() ? found->second : meshes.at("cube");

                const mat4 model = editor.world.world_matrix(entity);
                vec3 colour = renderer.colour;
                if (entity == editor.selected) colour = glm::mix(colour, vec3(1.0f), 0.3f); // so the selection reads in the image

                for (const auto& [mesh, base_color] : parts) {
                    ScenePush push;
                    push.mvp = view_projection * model;
                    push.color = vec4(colour * vec3(base_color), 1.0f);
                    // Exact for rotation and uniform scale; good enough until the real lighting arrives in M3.
                    push.light_object = vec4(glm::normalize(glm::inverse(mat3(model)) * light), 0.0f);
                    pipeline->push_constants(target->cmd, &push, sizeof(push));
                    mesh.draw(target->cmd);
                }
            }
            offscreen->end(target->cmd);
        }

        // Window pass: a clear, then the UI on top.
        swap.begin_rendering(*target, {0.005f, 0.006f, 0.008f, 1.0f});
        swap.end_rendering(*target);
        swap.begin_overlay(*target);
        ui.render(*target);
        swap.end_rendering(*target);

        if (!screenshot_path.empty() && max_frames >= 0 && frame >= max_frames) swap.request_capture();
        swap.end_frame();
        if (auto shot = swap.take_capture()) {
            if (write_bmp(screenshot_path, *shot)) BREZEL_INFO("editor", "saved {}", screenshot_path);
            else BREZEL_ERROR("editor", "could not write {}", screenshot_path);
        }
    }

    vkDeviceWaitIdle(context.device());
    if (viewport.texture != 0) ui.remove_texture(viewport.texture);
    BREZEL_INFO("editor", "bye after {:.2f}s", clock.total_seconds());
    return 0;
}
