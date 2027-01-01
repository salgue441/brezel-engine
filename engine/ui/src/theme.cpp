#include "brezel/ui/theme.hpp"

#include <imgui.h>

#include <cmath>

namespace brezel::ui {

namespace {

float srgb_to_linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

ImVec4 colour(u32 rgb, bool linear, float alpha = 1.0f) {
    float r = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
    float g = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f;
    float b = static_cast<float>(rgb & 0xFF) / 255.0f;
    if (linear) {
        r = srgb_to_linear(r);
        g = srgb_to_linear(g);
        b = srgb_to_linear(b);
    }
    return {r, g, b, alpha};
}

Palette g_palette;

} // namespace

const Palette& palette() { return g_palette; }

void apply_theme(const Theme& t, bool srgb_target, float dpi_scale) {
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle(); // start from known defaults so repeated calls do not accumulate scaling

    // Shape: compact density, generous rounding, borders only where they separate surfaces.
    style.WindowRounding = t.radius_panel;
    style.ChildRounding = t.radius_control;
    style.PopupRounding = t.radius_control;
    style.FrameRounding = t.radius_control - 1.0f;
    style.GrabRounding = t.radius_control;
    style.TabRounding = t.radius_control - 2.0f;
    style.ScrollbarRounding = 999.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.WindowPadding = {t.space_3, t.space_2 + 2.0f};
    style.FramePadding = {t.space_2, t.space_1 + 1.0f};
    style.ItemSpacing = {t.space_2, t.space_1 + 2.0f};
    style.ItemInnerSpacing = {t.space_1 + 2.0f, t.space_1};
    style.CellPadding = {t.space_2, 3.0f};
    style.IndentSpacing = 16.0f;
    style.ScrollbarSize = 9.0f;
    style.GrabMinSize = 10.0f;
    style.TabBarBorderSize = 1.0f;
    style.TabBarOverlineSize = 2.0f;
    style.TabMinWidthBase = 0.0f;
    style.SeparatorTextPadding = {t.space_2, 2.0f};
    style.DockingSeparatorSize = 1.0f;
    style.WindowTitleAlign = {0.0f, 0.5f};
    style.WindowMenuButtonPosition = ImGuiDir_None;
    style.SeparatorTextBorderSize = 1.0f;
    style.DockingSeparatorSize = 2.0f;

    // Sizes scale with the monitor; fonts scale through the font system.
    style.ScaleAllSizes(dpi_scale);
    style.FontSizeBase = t.font_size;
    style.FontScaleDpi = dpi_scale;

    const bool lin = srgb_target;
    auto store = [&](float (&out)[4], u32 rgb) {
        const ImVec4 c = colour(rgb, lin);
        out[0] = c.x;
        out[1] = c.y;
        out[2] = c.z;
        out[3] = c.w;
    };
    store(g_palette.success, t.success);
    store(g_palette.warning, t.warning);
    store(g_palette.danger, t.danger);
    store(g_palette.accent, t.accent);
    store(g_palette.text_dim, t.text_dim);
    store(g_palette.text, t.text);
    store(g_palette.panel, t.panel);
    store(g_palette.raised, t.raised);
    store(g_palette.border, t.border);
    store(g_palette.terminal, t.terminal);
    store(g_palette.grid, t.grid);
    store(g_palette.axis_x, t.axis_x);
    store(g_palette.axis_y, t.axis_y);
    store(g_palette.axis_z, t.axis_z);
    auto set = [&](ImGuiCol slot, u32 rgb, float alpha = 1.0f) { style.Colors[slot] = colour(rgb, lin, alpha); };

    set(ImGuiCol_Text, t.text);
    set(ImGuiCol_TextDisabled, t.text_disabled);
    set(ImGuiCol_WindowBg, t.panel);
    set(ImGuiCol_ChildBg, t.panel, 0.0f);
    set(ImGuiCol_PopupBg, t.overlay);
    set(ImGuiCol_Border, t.border);
    set(ImGuiCol_BorderShadow, 0x000000, 0.0f);

    set(ImGuiCol_FrameBg, t.raised);
    set(ImGuiCol_FrameBgHovered, t.overlay);
    set(ImGuiCol_FrameBgActive, t.overlay);

    set(ImGuiCol_TitleBg, t.bg);
    set(ImGuiCol_TitleBgActive, t.panel);
    set(ImGuiCol_TitleBgCollapsed, t.bg);
    set(ImGuiCol_MenuBarBg, t.bg);

    set(ImGuiCol_ScrollbarBg, t.panel, 0.0f);
    set(ImGuiCol_ScrollbarGrab, t.overlay);
    set(ImGuiCol_ScrollbarGrabHovered, t.text_disabled);
    set(ImGuiCol_ScrollbarGrabActive, t.text_dim);

    set(ImGuiCol_CheckMark, t.accent);
    set(ImGuiCol_SliderGrab, t.accent);
    set(ImGuiCol_SliderGrabActive, t.accent_hover);

    set(ImGuiCol_Button, t.raised);
    set(ImGuiCol_ButtonHovered, t.overlay);
    set(ImGuiCol_ButtonActive, t.accent_active);

    set(ImGuiCol_Header, t.raised);
    set(ImGuiCol_HeaderHovered, t.overlay);
    set(ImGuiCol_HeaderActive, t.accent_active);

    set(ImGuiCol_Separator, t.border);
    set(ImGuiCol_SeparatorHovered, t.accent);
    set(ImGuiCol_SeparatorActive, t.accent_hover);
    set(ImGuiCol_ResizeGrip, t.border, 0.0f);
    set(ImGuiCol_ResizeGripHovered, t.accent, 0.6f);
    set(ImGuiCol_ResizeGripActive, t.accent);

    set(ImGuiCol_Tab, t.bg);
    set(ImGuiCol_TabHovered, t.overlay);
    set(ImGuiCol_TabSelected, t.panel);
    set(ImGuiCol_TabSelectedOverline, t.accent);
    set(ImGuiCol_TabDimmed, t.bg);
    set(ImGuiCol_TabDimmedSelected, t.panel);
    set(ImGuiCol_TabDimmedSelectedOverline, t.text_disabled);

    set(ImGuiCol_DockingPreview, t.accent, 0.35f);
    set(ImGuiCol_DockingEmptyBg, t.bg);

    set(ImGuiCol_PlotLines, t.accent);
    set(ImGuiCol_PlotLinesHovered, t.accent_hover);
    set(ImGuiCol_PlotHistogram, t.accent);
    set(ImGuiCol_PlotHistogramHovered, t.accent_hover);

    set(ImGuiCol_TableHeaderBg, t.raised);
    set(ImGuiCol_TableBorderStrong, t.border);
    set(ImGuiCol_TableBorderLight, t.border, 0.6f);
    set(ImGuiCol_TableRowBg, 0x000000, 0.0f);
    set(ImGuiCol_TableRowBgAlt, 0xffffff, 0.02f);

    set(ImGuiCol_TextSelectedBg, t.accent, 0.35f);
    set(ImGuiCol_DragDropTarget, t.accent);
    set(ImGuiCol_ModalWindowDimBg, 0x000000, 0.55f);
}

} // namespace brezel::ui
