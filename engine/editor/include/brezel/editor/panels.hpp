#pragma once

#include "brezel/editor/editor.hpp"
#include "brezel/editor/gizmo.hpp"
#include "brezel/ui/ui.hpp"

#include <optional>

// The editor's dockable panels. Each draws one window and must be called between Ui::begin_frame() and Ui::render().
// They use Dear ImGui directly (they are the UI layer); the reusable widgets move into brezel::ui in step 2.7.

namespace brezel::editor {

// What the application gives the viewport panel and what it reports back, each frame.
struct ViewportState {
    ui::Ui::TextureId texture = 0; // the scene image to show; 0 draws an empty panel
    u32 width = 1;                 // the size, in pixels, the scene image should have to fill the panel
    u32 height = 1;
    bool hovered = false; // the mouse is over the image: camera controls apply

    // The camera that rendered the image, for the gizmos. Leave `has_camera` false to show no gizmos.
    bool has_camera = false;
    mat4 view_projection{1.0f};
    vec3 camera_position{0.0f};
    float focal = 1.0f; // projection[1][1]: how strongly the view magnifies (1 / tan(fov / 2))

    GizmoMode mode = GizmoMode::translate;
    bool gizmo_busy = false; // a gizmo handle is hovered or being dragged: the application should not treat clicks as picks

    std::optional<GizmoDrag> drag; // panel-owned: the drag in progress
};

void draw_menu_bar(Editor& editor);
void draw_hierarchy(Editor& editor);
void draw_inspector(Editor& editor);
void draw_console(Editor& editor);
void draw_viewport(Editor& editor, ViewportState& viewport);

} // namespace brezel::editor
