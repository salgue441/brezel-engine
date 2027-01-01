#include "brezel/editor/panels.hpp"

#include "brezel/ui/icons.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

// The viewport: the scene image, a small mode toolbar, and the transform gizmo for the selected entity. The gizmo is
// drawn on top of the image with the window's draw list; the maths of dragging it lives in gizmo.hpp.

namespace brezel::editor {

namespace {

constexpr float kHandlePixels = 96.0f; // how long the handles are on screen, whatever the distance
constexpr float kGrabPixels = 9.0f;    // how close the mouse has to be to a handle to take it
constexpr int kRingSegments = 64;

struct Rect {
    ImVec2 min;
    ImVec2 size;
};

struct Projected {
    ImVec2 point{0.0f, 0.0f};
    bool visible = false; // in front of the camera
};

Projected project(const ViewportState& viewport, const Rect& rect, const vec3& world) {
    const vec4 clip = viewport.view_projection * vec4(world, 1.0f);
    if (clip.w <= 1e-5f) return {};
    const vec2 ndc = vec2(clip) / clip.w;
    return {{rect.min.x + (ndc.x * 0.5f + 0.5f) * rect.size.x, rect.min.y + (ndc.y * 0.5f + 0.5f) * rect.size.y}, true};
}

float distance_to_segment(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
    const float abx = b.x - a.x;
    const float aby = b.y - a.y;
    const float length_sq = abx * abx + aby * aby;
    float t = length_sq > 1e-6f ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / length_sq : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float dx = p.x - (a.x + abx * t);
    const float dy = p.y - (a.y + aby * t);
    return std::sqrt(dx * dx + dy * dy);
}

ImU32 colour(const float* c, float brighten = 0.0f, float alpha = 1.0f) {
    const float r = c[0] + (1.0f - c[0]) * brighten;
    const float g = c[1] + (1.0f - c[1]) * brighten;
    const float b = c[2] + (1.0f - c[2]) * brighten;
    return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, c[3] * alpha));
}

// One axis handle, as the screen-space polyline the mouse is tested against and the drawing follows.
struct Handle {
    std::vector<ImVec2> points;
    std::vector<bool> joined; // joined[i]: segment points[i] -> points[i + 1] is drawn (both ends visible)
    ImVec2 tip{0.0f, 0.0f};   // translate and scale: the end of the axis
    ImVec2 heading{1.0f, 0.0f}; // and the screen direction it points in
};

Handle build_handle(const ViewportState& viewport, const Rect& rect, GizmoMode mode, const mat4& world, int axis,
                    float length) {
    Handle handle;
    const vec3 origin = vec3(world[3]);
    const vec3 direction = gizmo_axis(mode, world, axis);

    if (mode == GizmoMode::rotate) {
        const vec3 helper = std::fabs(direction.y) < 0.9f ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f);
        const vec3 u = glm::normalize(glm::cross(direction, helper));
        const vec3 v = glm::cross(direction, u);
        std::vector<bool> visible;
        for (int i = 0; i <= kRingSegments; ++i) {
            const float angle = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(kRingSegments);
            const Projected p = project(viewport, rect, origin + (u * std::cos(angle) + v * std::sin(angle)) * length * 0.8f);
            handle.points.push_back(p.point);
            visible.push_back(p.visible);
        }
        for (usize i = 0; i + 1 < handle.points.size(); ++i) handle.joined.push_back(visible[i] && visible[i + 1]);
        return handle;
    }

    const Projected a = project(viewport, rect, origin);
    const Projected b = project(viewport, rect, origin + direction * length);
    handle.points = {a.point, b.point};
    handle.joined = {a.visible && b.visible};
    handle.tip = b.point;
    const float dx = b.point.x - a.point.x;
    const float dy = b.point.y - a.point.y;
    const float norm = std::sqrt(dx * dx + dy * dy);
    if (norm > 1e-3f) handle.heading = {dx / norm, dy / norm};
    return handle;
}

float distance_to_handle(const Handle& handle, const ImVec2& mouse) {
    float best = 1e9f;
    for (usize i = 0; i + 1 < handle.points.size(); ++i)
        if (handle.joined[i]) best = std::min(best, distance_to_segment(mouse, handle.points[i], handle.points[i + 1]));
    return best;
}

void draw_handle(ImDrawList& list, const Handle& handle, GizmoMode mode, const float* tint, bool emphasised, float dpi) {
    const float width = (emphasised ? 3.5f : 2.5f) * dpi;
    const ImU32 line = colour(tint, emphasised ? 0.35f : 0.0f);
    const ImU32 outline = IM_COL32(0, 0, 0, 120);

    for (int pass = 0; pass < 2; ++pass) {
        for (usize i = 0; i + 1 < handle.points.size(); ++i) {
            if (!handle.joined[i]) continue;
            if (pass == 0) list.AddLine(handle.points[i], handle.points[i + 1], outline, width + 2.0f * dpi);
            else list.AddLine(handle.points[i], handle.points[i + 1], line, width);
        }
    }

    if (mode == GizmoMode::rotate) return;
    const float size = (emphasised ? 7.5f : 6.0f) * dpi;
    const ImVec2 tip = handle.tip;
    if (mode == GizmoMode::translate) {
        const ImVec2 h = handle.heading;
        const ImVec2 side(-h.y, h.x);
        const ImVec2 tail(tip.x - h.x * size * 1.8f, tip.y - h.y * size * 1.8f);
        const ImVec2 front(tip.x + h.x * size * 0.6f, tip.y + h.y * size * 0.6f);
        const ImVec2 left(tail.x + side.x * size, tail.y + side.y * size);
        const ImVec2 right(tail.x - side.x * size, tail.y - side.y * size);
        list.AddTriangleFilled(front, left, right, line);
    } else {
        list.AddRectFilled({tip.x - size * 0.75f, tip.y - size * 0.75f}, {tip.x + size * 0.75f, tip.y + size * 0.75f}, line,
                           2.0f * dpi);
    }
}

bool mode_button(const char* label, bool active) {
    const ui::Palette& p = ui::palette();
    const float dpi = ImGui::GetStyle().FontScaleDpi;
    const ImVec4 accent(p.accent[0], p.accent[1], p.accent[2], p.accent[3]);
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(accent.x, accent.y, accent.z, 0.30f) : ImVec4(0.0f, 0.0f, 0.0f, 0.45f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(accent.x, accent.y, accent.z, 0.40f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(accent.x, accent.y, accent.z, 0.50f));
    ImGui::PushStyleColor(ImGuiCol_Text, active ? accent : ImVec4(p.text[0], p.text[1], p.text[2], p.text[3]));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 999.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(11.0f * dpi, 4.0f * dpi));
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    return pressed;
}

Ray mouse_ray(const ViewportState& viewport, const Rect& rect) {
    const ImVec2 mouse = ImGui::GetMousePos();
    const vec2 ndc((mouse.x - rect.min.x) / rect.size.x * 2.0f - 1.0f, (mouse.y - rect.min.y) / rect.size.y * 2.0f - 1.0f);
    return screen_ray(ndc, viewport.view_projection, viewport.camera_position);
}

} // namespace

void draw_viewport(Editor& editor, ViewportState& viewport) {
    const ui::Palette& pal = ui::palette();
    const float dpi = ImGui::GetStyle().FontScaleDpi;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const std::string title = std::string(ui::icon::eye) + "  Viewport###viewport";
    if (ImGui::Begin(title.c_str())) {
        const ImVec2 size = ImGui::GetContentRegionAvail();
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        viewport.width = static_cast<u32>(std::max(size.x * scale.x, 1.0f));
        viewport.height = static_cast<u32>(std::max(size.y * scale.y, 1.0f));
        const bool drawn = viewport.texture != 0 && size.x >= 1.0f && size.y >= 1.0f;
        if (drawn) ImGui::Image(ImTextureRef(viewport.texture), size);
        viewport.hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_None);
        viewport.gizmo_busy = viewport.drag.has_value();

        if (drawn) {
            const Rect rect{ImGui::GetItemRectMin(), ImGui::GetItemRectSize()};
            ImGuiIO& io = ImGui::GetIO();

            // Mode toolbar, floating over the top-left corner of the image.
            ImGui::SetCursorScreenPos({rect.min.x + 10.0f * dpi, rect.min.y + 10.0f * dpi});
            bool over_toolbar = false;
            const std::array<std::pair<const char*, GizmoMode>, 3> modes = {{{"Move  W", GizmoMode::translate},
                                                                             {"Rotate  E", GizmoMode::rotate},
                                                                             {"Scale  R", GizmoMode::scale}}};
            for (usize i = 0; i < modes.size(); ++i) {
                if (i > 0) ImGui::SameLine();
                if (mode_button(modes[i].first, viewport.mode == modes[i].second)) {
                    viewport.mode = modes[i].second;
                    viewport.drag.reset();
                }
                over_toolbar |= ImGui::IsItemHovered();
            }

            // Keys, unless the mouse is steering the camera (W is forward then) or a text box has the keyboard.
            const bool keys_ok = (viewport.hovered || ImGui::IsWindowFocused()) && !io.WantTextInput && !io.MouseDown[1];
            if (keys_ok) {
                const GizmoMode before = viewport.mode;
                if (ImGui::IsKeyPressed(ImGuiKey_W, false)) viewport.mode = GizmoMode::translate;
                if (ImGui::IsKeyPressed(ImGuiKey_E, false)) viewport.mode = GizmoMode::rotate;
                if (ImGui::IsKeyPressed(ImGuiKey_R, false)) viewport.mode = GizmoMode::scale;
                if (viewport.mode != before) viewport.drag.reset();
            }

            if (!viewport.has_camera || !editor.has_selection()) {
                viewport.drag.reset();
            } else {
                const Entity entity = editor.selected;
                const mat4 world = editor.world.world_matrix(entity);
                const vec3 origin = vec3(world[3]);

                // Handles keep one size on screen: a world length that projects to kHandlePixels at this distance.
                const float distance = std::max(glm::length(origin - viewport.camera_position), 0.01f);
                const float length =
                    kHandlePixels * dpi * distance / (0.5f * rect.size.y * std::max(viewport.focal, 1e-3f));

                std::array<Handle, 3> handles;
                for (int i = 0; i < 3; ++i) handles[static_cast<usize>(i)] = build_handle(viewport, rect, viewport.mode, world, i, length);

                // Which handle the mouse is over, if any.
                int hot = -1;
                if (!viewport.drag && viewport.hovered && !over_toolbar && !io.MouseDown[1]) {
                    float best = kGrabPixels * dpi;
                    for (int i = 0; i < 3; ++i) {
                        const float d = distance_to_handle(handles[static_cast<usize>(i)], io.MousePos);
                        if (d < best) {
                            best = d;
                            hot = i;
                        }
                    }
                }
                if (hot >= 0) {
                    viewport.gizmo_busy = true;
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                        viewport.drag = begin_drag(viewport.mode, hot, world, mouse_ray(viewport, rect));
                }

                if (viewport.drag) {
                    viewport.gizmo_busy = true;
                    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                        if (const auto moved = drag_world_matrix(*viewport.drag, mouse_ray(viewport, rect))) {
                            const Entity parent = editor.world.parent(entity);
                            const mat4 parent_world = parent != null_entity ? editor.world.world_matrix(parent) : mat4(1.0f);
                            editor.world.get<Transform>(entity) = Transform::from_matrix(glm::inverse(parent_world) * *moved);
                            editor.mark_changed();
                        }
                    } else {
                        viewport.drag.reset();
                    }
                }

                const int active = viewport.drag ? viewport.drag->axis : -1;
                const float* tints[3] = {pal.axis_x, pal.axis_y, pal.axis_z};
                ImDrawList& list = *ImGui::GetWindowDrawList();
                list.PushClipRect(rect.min, {rect.min.x + rect.size.x, rect.min.y + rect.size.y}, true);
                for (int i = 0; i < 3; ++i) {
                    const bool emphasised = i == hot || i == active;
                    if (active >= 0 && i != active) continue; // while dragging only the dragged handle is shown
                    draw_handle(list, handles[static_cast<usize>(i)], viewport.mode, tints[i], emphasised, dpi);
                }
                const Projected centre = project(viewport, rect, origin);
                if (centre.visible) {
                    list.AddCircleFilled(centre.point, 4.5f * dpi, IM_COL32(0, 0, 0, 140));
                    list.AddCircleFilled(centre.point, 3.0f * dpi, IM_COL32(245, 246, 250, 230));
                }
                list.PopClipRect();
            }
        } else {
            viewport.drag.reset();
        }
    } else {
        viewport.hovered = false;
        viewport.gizmo_busy = false;
        viewport.drag.reset();
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace brezel::editor
