#pragma once

#include "brezel/editor/editor.hpp"
#include "brezel/ui/ui.hpp"

// The editor's dockable panels. Each draws one window and must be called between Ui::begin_frame() and Ui::render().
// They use Dear ImGui directly (they are the UI layer); the reusable widgets move into brezel::ui in step 2.7.

namespace brezel::editor {

// What the viewport panel reports back to the application each frame.
struct ViewportState {
    ui::Ui::TextureId texture = 0; // the scene image to show; 0 draws an empty panel
    u32 width = 1;                 // the size, in pixels, the scene image should have to fill the panel
    u32 height = 1;
    bool hovered = false; // the mouse is over the image: camera controls apply
};

void draw_menu_bar(Editor& editor);
void draw_hierarchy(Editor& editor);
void draw_inspector(Editor& editor);
void draw_console(Editor& editor);
void draw_viewport(ViewportState& viewport);

} // namespace brezel::editor
