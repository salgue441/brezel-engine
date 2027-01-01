#pragma once

#include "brezel/core/types.hpp"

namespace brezel::ui {

// Design tokens for the dark theme (docs/ui.md section 4). Colours are authored as sRGB 0xRRGGBB, the way a designer
// reads them; apply_theme converts them when the render target is an sRGB format.
struct Theme {
    // Surfaces, darkest to lightest
    u32 bg = 0x111216;      // behind everything, the dock background
    u32 panel = 0x181a20;   // panel bodies
    u32 raised = 0x21242c;  // controls at rest, table headers
    u32 overlay = 0x2a2e38; // popups, hovered controls
    u32 border = 0x2d313b;
    u32 terminal = 0x0c0d11; // the console's background, a step darker than the panels
    u32 grid = 0x2a2e38;     // grid lines in graphs

    // Text
    u32 text = 0xe7e9ef;
    u32 text_dim = 0x9aa1b3;
    u32 text_disabled = 0x5d6475;

    // Accent and semantics
    u32 accent = 0x7b93ff;
    u32 accent_hover = 0x96a9ff;
    u32 accent_active = 0x5f79ea;
    u32 success = 0x4fd18b;
    u32 warning = 0xf2b84b;
    u32 danger = 0xef6b73;

    // Per-axis colours, used the same way for fields, gizmos and debug drawing
    u32 axis_x = 0xef5b6b;
    u32 axis_y = 0x6bd17a;
    u32 axis_z = 0x5b9bef;

    // Shape and spacing, in logical pixels
    float radius_control = 6.0f;
    float radius_panel = 8.0f;
    float space_1 = 4.0f;
    float space_2 = 8.0f;
    float space_3 = 12.0f;

    // Type scale
    float font_size = 14.0f;
};

// Resolves the tokens into Dear ImGui's style and colour table. `srgb_target` must be true when the framebuffer is an
// sRGB format (the hardware then encodes on write, so colours have to be linear going in). `dpi_scale` is the window's
// content scale.
void apply_theme(const Theme& theme, bool srgb_target, float dpi_scale);

// The semantic colours as RGBA floats in the colour space ImGui expects for the current target (linear for sRGB), for
// code that draws with explicit colours, such as log levels.
struct Palette {
    float success[4]{};
    float warning[4]{};
    float danger[4]{};
    float accent[4]{};
    float text_dim[4]{};
    float text[4]{};
    float panel[4]{};
    float raised[4]{};
    float border[4]{};
    float terminal[4]{};
    float grid[4]{};
    float axis_x[4]{};
    float axis_y[4]{};
    float axis_z[4]{};
};
const Palette& palette(); // filled by apply_theme

} // namespace brezel::ui
