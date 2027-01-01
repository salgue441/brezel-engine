#pragma once

// Codepoints in assets/fonts/Phosphor.ttf (regular weight), as UTF-8 strings ready to concatenate into labels:
//   ImGui::Begin(ICON_GAUGE " Performance")
// Add an icon here when a screen needs one; look the codepoint up in Phosphor's style.css (`.ph-NAME:before`). They are
// written as \u escapes so the source stays readable and a wrong codepoint can be found by eye.
namespace brezel::ui::icon {

inline constexpr const char* gauge = "";
inline constexpr const char* cube = "";
inline constexpr const char* gear = "";
inline constexpr const char* play = "";
inline constexpr const char* pause = "";
inline constexpr const char* folder = "";
inline constexpr const char* info = "";
inline constexpr const char* stack = "";
inline constexpr const char* eye = "";
inline constexpr const char* lightbulb = "";
inline constexpr const char* list_bullets = "";
inline constexpr const char* sliders = "";         // sliders-horizontal
inline constexpr const char* terminal = "";        // terminal-window
inline constexpr const char* tree_structure = "";

} // namespace brezel::ui::icon
