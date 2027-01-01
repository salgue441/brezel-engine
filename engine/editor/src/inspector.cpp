#include "brezel/editor/panels.hpp"

#include "brezel/ui/icons.hpp"

#include <glm/gtc/quaternion.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <format>
#include <string>

namespace brezel::editor {

namespace {

using reflect::FieldInfo;
using reflect::Kind;
using reflect::TypeDesc;

int string_resize_callback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* text = static_cast<std::string*>(data->UserData);
        text->resize(static_cast<usize>(data->BufTextLen));
        data->Buf = text->data();
    }
    return 0;
}

// A text box that edits a std::string in place, growing it as needed.
bool input_string(const char* id, std::string& text) {
    return ImGui::InputText(id, text.data(), text.capacity() + 1, ImGuiInputTextFlags_CallbackResize,
                            string_resize_callback, &text);
}

bool looks_like_colour(const FieldInfo* info) {
    if (!info) return false;
    std::string lower = info->name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    return lower.find("colo") != std::string::npos;
}

// "shadow_bias" -> "Shadow bias"
std::string display_name(const std::string& field) {
    std::string out = field;
    std::replace(out.begin(), out.end(), '_', ' ');
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

// `n` drag fields side by side, filling the column. Each has a thin bar in its axis colour at the left edge and its axis
// letter in front of the number, so X, Y and Z can be told apart without reading a label.
bool draw_vector(float* values, int n, float speed, int decimals) {
    const ui::Palette& pal = ui::palette();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float dpi = style.FontScaleDpi;
    const float gap = style.ItemInnerSpacing.x;
    const float each = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
    const float* tints[] = {pal.axis_x, pal.axis_y, pal.axis_z, pal.text_dim};
    const char letters[] = {'X', 'Y', 'Z', 'W'};
    const bool letters_fit = each >= 64.0f * dpi; // a narrow inspector shows just the numbers and the coloured bars

    bool changed = false;
    for (int i = 0; i < n; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, gap);
        char format[16];
        if (letters_fit) std::snprintf(format, sizeof(format), "%c %%.%df", letters[i], decimals);
        else std::snprintf(format, sizeof(format), "%%.%df", decimals);

        ImGui::PushID(i);
        ImGui::SetNextItemWidth(each);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        changed |= ImGui::DragFloat("##c", &values[i], speed, 0.0f, 0.0f, format);
        const float height = ImGui::GetItemRectSize().y;
        const float* t = tints[i];
        const ImU32 tint = ImGui::ColorConvertFloat4ToU32(ImVec4(t[0], t[1], t[2], t[3]));
        ImGui::GetWindowDrawList()->AddRectFilled(origin, ImVec2(origin.x + 3.0f * dpi, origin.y + height), tint,
                                                  style.FrameRounding, ImDrawFlags_RoundCornersLeft);
        ImGui::PopID();
    }
    return changed;
}

// One editing widget, filling the value column. Returns true when the value changed this frame.
bool draw_scalar(const TypeDesc& desc, void* value, const FieldInfo* info) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    switch (desc.kind) {
    case Kind::Bool: return ImGui::Checkbox("##v", static_cast<bool*>(value));
    case Kind::I32: return ImGui::DragInt("##v", static_cast<int*>(value), 0.25f);
    case Kind::U32: return ImGui::DragScalar("##v", ImGuiDataType_U32, value, 0.25f);
    case Kind::I64: return ImGui::DragScalar("##v", ImGuiDataType_S64, value, 0.25f);
    case Kind::U64: return ImGui::DragScalar("##v", ImGuiDataType_U64, value, 0.25f);
    case Kind::F64: return ImGui::DragScalar("##v", ImGuiDataType_Double, value, 0.01f);
    case Kind::F32: {
        const bool ranged = info && info->min && info->max;
        const float lo = ranged ? *info->min : 0.0f;
        const float hi = ranged ? *info->max : 0.0f;
        const float speed = ranged ? std::max((hi - lo) / 400.0f, 0.0001f) : 0.01f;
        return ImGui::DragFloat("##v", static_cast<float*>(value), speed, lo, hi, "%.3f",
                                ranged ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None);
    }
    case Kind::Vec2: return draw_vector(&static_cast<vec2*>(value)->x, 2, 0.01f, 2);
    case Kind::Vec3: {
        auto* v = static_cast<vec3*>(value);
        return looks_like_colour(info) ? ImGui::ColorEdit3("##v", &v->x) : draw_vector(&v->x, 3, 0.01f, 2);
    }
    case Kind::Vec4: {
        auto* v = static_cast<vec4*>(value);
        return looks_like_colour(info) ? ImGui::ColorEdit4("##v", &v->x) : draw_vector(&v->x, 4, 0.01f, 2);
    }
    case Kind::Quat: {
        // Shown as Euler angles in degrees, which is what people can read.
        auto* q = static_cast<glm::quat*>(value);
        vec3 degrees = glm::degrees(glm::eulerAngles(*q));
        for (int i = 0; i < 3; ++i)
            if (std::fabs(degrees[i]) < 0.05f) degrees[i] = 0.0f; // no "-0.0" from rounding noise
        if (!draw_vector(&degrees.x, 3, 0.5f, 1)) return false;
        *q = glm::quat(glm::radians(degrees));
        return true;
    }
    case Kind::Enum: {
        const auto& enumeration = *desc.enumeration;
        const i64 current = reflect::enum_get(desc, value);
        const std::string* current_name = enumeration.name_of(current);
        bool changed = false;
        if (ImGui::BeginCombo("##v", current_name ? current_name->c_str() : "?")) {
            for (const auto& [name, number] : enumeration.values) {
                const bool selected = number == current;
                if (ImGui::Selectable(name.c_str(), selected)) {
                    reflect::enum_set(desc, value, number);
                    changed = true;
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        return changed;
    }
    case Kind::String: return input_string("##v", *static_cast<std::string*>(value));
    case Kind::Struct:
    case Kind::Array: break; // rows of their own, see draw_row
    }
    return false;
}

// A row of the property table: a label in the first column and the editor in the second. Structs and arrays open
// into rows of their own. `remove_requested` is set when the user asks to delete this row (array elements only).
bool draw_row(const std::string& label, const TypeDesc& desc, void* value, const FieldInfo* info,
              bool* remove_requested = nullptr) {
    bool changed = false;
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::PushID(label.c_str());

    auto remove_menu = [&] {
        if (remove_requested && ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem("Remove")) *remove_requested = true;
            ImGui::EndPopup();
        }
    };

    if (desc.kind == Kind::Struct) {
        const bool open = ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        remove_menu();
        if (open) {
            for (const auto& field : desc.type->fields)
                changed |= draw_row(display_name(field.name), field.desc, field.access(value), &field);
            ImGui::TreePop();
        }
    } else if (desc.kind == Kind::Array) {
        const auto& array = *desc.array;
        const bool open = ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        remove_menu();
        ImGui::TableSetColumnIndex(1);
        ImGui::TextDisabled("%zu items", static_cast<size_t>(array.size(value)));
        ImGui::SameLine();
        const bool add = ImGui::SmallButton("Add");
        if (open) {
            int remove_at = -1;
            for (usize i = 0; i < array.size(value); ++i) {
                bool remove = false;
                changed |= draw_row(std::format("[{}]", i), array.element, array.at(value, i), nullptr, &remove);
                if (remove) remove_at = static_cast<int>(i);
            }
            if (remove_at >= 0) {
                array.erase(value, static_cast<usize>(remove_at));
                changed = true;
            }
            ImGui::TreePop();
        }
        if (add) {
            array.resize(value, array.size(value) + 1);
            changed = true;
        }
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label.c_str());
        remove_menu();
        ImGui::TableSetColumnIndex(1);
        const bool read_only = info && info->read_only;
        if (read_only) ImGui::BeginDisabled();
        changed = draw_scalar(desc, value, info);
        if (read_only) ImGui::EndDisabled();
        if (info && !info->tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", info->tooltip.c_str());
    }

    ImGui::PopID();
    return changed;
}

} // namespace

void draw_inspector(Editor& editor) {
    const std::string title = std::string(ui::icon::sliders) + "  Inspector###inspector";
    if (ImGui::Begin(title.c_str())) {
        if (!editor.has_selection()) {
            ImGui::TextDisabled("Select an entity in the hierarchy.");
        } else {
            const Entity entity = editor.selected;
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (input_string("##name", editor.world.get<Name>(entity).value)) editor.mark_changed();
            ImGui::Spacing();

            const ComponentRegistry::Entry* to_remove = nullptr;
            for (const auto& entry : editor.components.entries()) {
                // The editor owns the world, so handing out a mutable pointer here is fine.
                void* component = const_cast<void*>(entry.get(editor.world.registry(), entity));
                if (!component) continue;

                ImGui::PushID(entry.type->name.c_str());
                const bool open = ImGui::CollapsingHeader(entry.type->name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
                if (entry.removable && ImGui::BeginPopupContextItem()) {
                    if (ImGui::MenuItem("Remove component")) to_remove = &entry;
                    ImGui::EndPopup();
                }
                if (open && ImGui::BeginTable("props", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 0.4f);
                    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
                    for (const auto& field : entry.type->fields)
                        if (draw_row(display_name(field.name), field.desc, field.access(component), &field))
                            editor.mark_changed();
                    ImGui::EndTable();
                }
                ImGui::PopID();
            }
            if (to_remove) {
                to_remove->remove(editor.world.registry(), entity);
                editor.mark_changed();
            }

            ImGui::Spacing();
            if (ImGui::Button("Add component", ImVec2(-FLT_MIN, 0.0f))) ImGui::OpenPopup("add_component");
            if (ImGui::BeginPopup("add_component")) {
                bool any = false;
                for (const auto& entry : editor.components.entries()) {
                    if (entry.get(editor.world.registry(), entity)) continue;
                    any = true;
                    if (ImGui::MenuItem(entry.type->name.c_str())) {
                        entry.add(editor.world.registry(), entity);
                        editor.mark_changed();
                    }
                }
                if (!any) ImGui::TextDisabled("Every component is already on this entity.");
                ImGui::EndPopup();
            }
        }
    }
    ImGui::End();
}

} // namespace brezel::editor
