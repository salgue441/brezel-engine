#include "brezel/editor/panels.hpp"

#include "brezel/ui/icons.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstring>
#include <string>
#include <vector>

namespace brezel::editor {

namespace {

constexpr const char* kEntityPayload = "BREZEL_ENTITY";

// Changes are collected while the tree is drawn and applied afterwards: editing the hierarchy mid-walk would
// invalidate the child lists being iterated.
struct PendingEdits {
    Entity reparent_child = null_entity;
    Entity reparent_to = null_entity;
    bool reparent = false;
    Entity add_child_to = null_entity;
    bool add_child = false;
    Entity remove = null_entity;
};

void draw_node(Editor& editor, Entity entity, PendingEdits& pending) {
    const auto child_span = editor.world.children(entity);
    const std::vector<Entity> children(child_span.begin(), child_span.end());

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen;
    if (children.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
    if (editor.selected == entity) flags |= ImGuiTreeNodeFlags_Selected;

    ImGui::PushID(static_cast<int>(entt::to_integral(entity)));
    const std::string label = std::string(ui::icon::cube) + "  " + editor.world.get<Name>(entity).value;
    const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) editor.selected = entity;

    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kEntityPayload, &entity, sizeof(entity));
        ImGui::TextUnformatted(editor.world.get<Name>(entity).value.c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kEntityPayload)) {
            Entity dragged;
            std::memcpy(&dragged, payload->Data, sizeof(dragged));
            pending.reparent = true;
            pending.reparent_child = dragged;
            pending.reparent_to = entity;
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem()) {
        editor.selected = entity;
        if (ImGui::MenuItem("Add child")) {
            pending.add_child = true;
            pending.add_child_to = entity;
        }
        if (ImGui::MenuItem("Delete")) pending.remove = entity;
        ImGui::EndPopup();
    }

    if (open) {
        for (const Entity child : children) draw_node(editor, child, pending);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

ImVec4 level_colour(LogLevel level) {
    const auto& p = ui::palette();
    const float* c = level == LogLevel::error  ? p.danger
                     : level == LogLevel::warn ? p.warning
                     : level == LogLevel::info ? nullptr
                                               : p.text_dim;
    if (!c) return ImGui::GetStyle().Colors[ImGuiCol_Text];
    return {c[0], c[1], c[2], c[3]};
}

const char* level_name(LogLevel level) {
    switch (level) {
    case LogLevel::trace: return "trace";
    case LogLevel::info: return "info";
    case LogLevel::warn: return "warn";
    case LogLevel::error: return "error";
    }
    return "";
}

} // namespace

void draw_menu_bar(Editor& editor) {
    if (!ImGui::BeginMainMenuBar()) return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New scene")) editor.new_scene();
        if (ImGui::MenuItem("Save scene")) (void)editor.save_scene();
        if (ImGui::MenuItem("Load scene")) (void)editor.load_scene();
        ImGui::Separator();
        std::string path = editor.scene_path.string();
        ImGui::SetNextItemWidth(320.0f * ImGui::GetStyle().FontScaleDpi);
        path.reserve(260);
        if (ImGui::InputText("Path", path.data(), path.capacity() + 1, ImGuiInputTextFlags_CallbackResize,
                             [](ImGuiInputTextCallbackData* d) {
                                 if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
                                     auto* s = static_cast<std::string*>(d->UserData);
                                     s->resize(static_cast<usize>(d->BufTextLen));
                                     d->Buf = s->data();
                                 }
                                 return 0;
                             },
                             &path))
            editor.scene_path = path;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Add entity")) editor.create_entity(editor.has_selection() ? editor.selected : null_entity);
        if (ImGui::MenuItem("Delete entity", nullptr, false, editor.has_selection())) editor.delete_entity(editor.selected);
        ImGui::EndMenu();
    }

    if (!editor.status.empty()) {
        const float width = ImGui::CalcTextSize(editor.status.c_str()).x;
        ImGui::SameLine(ImGui::GetWindowWidth() - width - ImGui::GetStyle().WindowPadding.x);
        ImGui::TextDisabled("%s", editor.status.c_str());
    }
    ImGui::EndMainMenuBar();
}

void draw_hierarchy(Editor& editor) {
    const std::string title = std::string(ui::icon::tree_structure) + "  Hierarchy###hierarchy";
    if (ImGui::Begin(title.c_str())) {
        if (ImGui::Button("Add entity")) editor.create_entity(null_entity);
        ImGui::Spacing();

        PendingEdits pending;
        const auto roots = editor.world.roots();
        const std::vector<Entity> root_list(roots.begin(), roots.end());
        for (const Entity root : root_list) draw_node(editor, root, pending);

        // The empty space below the tree: drop here to move an entity to the top level, click to deselect.
        const ImVec2 rest = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("##tree_background", ImVec2(-FLT_MIN, std::max(rest.y, 24.0f)));
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) editor.selected = null_entity;
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kEntityPayload)) {
                std::memcpy(&pending.reparent_child, payload->Data, sizeof(Entity));
                pending.reparent_to = null_entity;
                pending.reparent = true;
            }
            ImGui::EndDragDropTarget();
        }

        if (pending.reparent && editor.world.valid(pending.reparent_child)) {
            if (!editor.reparent(pending.reparent_child, pending.reparent_to))
                editor.status = "Cannot move an entity into itself or its own children";
        }
        if (pending.add_child) editor.create_entity(pending.add_child_to);
        if (pending.remove != null_entity) editor.delete_entity(pending.remove);
    }
    ImGui::End();
}

void draw_console(Editor& editor) {
    const std::string title = std::string(ui::icon::terminal) + "  Console###console";
    if (ImGui::Begin(title.c_str())) {
        static bool show_info = true;
        static bool show_warn = true;
        static bool show_error = true;
        if (ImGui::Button("Clear")) editor.console.clear();
        ImGui::SameLine();
        ImGui::Checkbox("Info", &show_info);
        ImGui::SameLine();
        ImGui::Checkbox("Warnings", &show_warn);
        ImGui::SameLine();
        ImGui::Checkbox("Errors", &show_error);
        ImGui::Separator();

        static u64 last_revision = 0;
        if (ImGui::BeginChild("##lines", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
            editor.console.visit([&](const ConsoleLine& line) {
                const bool shown = line.level == LogLevel::error ? show_error : line.level == LogLevel::warn ? show_warn : show_info;
                if (!shown) return;
                ImGui::PushStyleColor(ImGuiCol_Text, level_colour(line.level));
                ImGui::Text("%-5s [%s] %s", level_name(line.level), line.category.c_str(), line.message.c_str());
                ImGui::PopStyleColor();
            });
            // Follow new lines, unless the user scrolled up to read something.
            const u64 revision = editor.console.revision();
            if (revision != last_revision && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f) ImGui::SetScrollHereY(1.0f);
            last_revision = revision;
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

void draw_viewport(ViewportState& viewport) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const std::string title = std::string(ui::icon::eye) + "  Viewport###viewport";
    if (ImGui::Begin(title.c_str())) {
        const ImVec2 size = ImGui::GetContentRegionAvail();
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        viewport.width = static_cast<u32>(std::max(size.x * scale.x, 1.0f));
        viewport.height = static_cast<u32>(std::max(size.y * scale.y, 1.0f));
        if (viewport.texture != 0 && size.x >= 1.0f && size.y >= 1.0f) ImGui::Image(ImTextureRef(viewport.texture), size);
        viewport.hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_None);
    } else {
        viewport.hovered = false;
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace brezel::editor
