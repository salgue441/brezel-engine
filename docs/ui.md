# Brezel UI: design

Status: draft 0.2. **Dear ImGui (docking branch) is the foundation; the look, widgets and motion are ours.** Nobody should be able to tell it is ImGui by looking at it.

## 1. Approach

- Use ImGui for what it is good at: immediate-mode ergonomics, text input, docking, input routing, and a huge amount of solved edge cases.
- Replace what makes it look like ImGui: the default style, fonts, widgets, window chrome, spacing, motion and icons.
- Hide ImGui behind our own thin layer, `brezel::ui`. **Editor code never calls `ImGui::` directly**; it calls `ui::` wrappers. That keeps the look in one place and keeps the door open to replacing the internals later if we ever outgrow ImGui.
  - *Where this stands (step 2.5):* the editor panels in `engine/editor` (hierarchy, inspector, console, viewport) still call ImGui directly, because the wrappers do not exist yet. Moving the reusable parts (property rows, tree rows, buttons) into `brezel::ui` is step 2.7; until then `engine/editor` is the only place outside `engine/ui` allowed to include `imgui.h`.

The UI serves the editor and the demo-mode panels and HUD. In-game UI for shipped games is not a goal of this layer (see section 11).

## 2. Layers

```
 editor / demo code
        │  ui::property_grid, ui::button, ui::toggle ...
        ▼
 brezel::ui   (our widgets, theme, motion, icons, layout helpers)
        │
        ▼
 Dear ImGui (docking branch, vendored fork with a short patch list)
        │
        ▼
 UI render backend (starts as stock Vulkan backend, later our RHI pass)
```

**Vendoring policy:** ImGui lives in `third_party/imgui` as a fork or submodule pinned to a commit. Keep a `PATCHES.md` listing every local change (docking tab bar hooks, window chrome, anything else). The fewer patches, the easier upgrades are.

## 3. Visual direction (to be refined with real mock-ups)

A proposal to react to; change it freely.

- **Feel:** dark, calm, flat with soft elevation; closer to a modern design tool than to a classic game editor.
- **Surfaces:** 4 levels of dark grey (`bg`, `panel`, `raised`, `overlay`), separated by subtle 1 px borders and shadows rather than heavy outlines.
- **Accent:** one accent colour for selection, focus and primary actions, plus semantic colours (success, warning, danger). Per-axis colours for X, Y, Z that are used consistently (fields, gizmos, debug draw).
- **Shape:** 6 px radius on controls, 8 to 10 px on panels, pill shapes for toggles and tags.
- **Type:** a clean sans (Inter or similar) for UI, a monospace (JetBrains Mono or similar) for the console and numbers, a single icon font or SVG atlas (Lucide or Phosphor). A defined type scale (11, 12, 13, 15, 20).
- **Density:** compact by default (editor), a comfortable mode for the demo launcher and HUD.
- **Motion:** short, springy transitions for hover, press, expand and panel changes; nothing slower than 200 ms; a reduced-motion setting.

## 4. Theme system

- **Design tokens** in a data file (`theme.json`): colours, spacing scale (2, 4, 8, 12, 16, 24), radii, border widths, shadow levels, font sizes, motion durations and easings.
- A `Theme` object resolves tokens into `ImGuiStyle` and the full `ImGuiCol` table at startup and on change, and exposes the tokens to our own widgets.
- **Hot reload:** edit `theme.json`, see the editor restyle live. Dark first; light and a high-contrast variant later.
- **DPI:** logical pixels everywhere; fonts rebuilt at the device scale; 1 px lines snapped to the pixel grid; per-monitor DPI changes handled.
- **Fonts:** loaded through ImGui's FreeType builder with proper hinting settings, multiple weights (regular, medium, semibold), the icon font merged in, and fallbacks for non-Latin scripts.

## 5. Custom widgets (`brezel::ui`)

Drawn with `ImDrawList` (rounded rectangles, gradients, layered soft shadows, clipping) on top of ImGui's item and ID system, so interaction still works for free.

- **Basics:** button (primary, secondary, ghost, danger, icon), toggle switch, checkbox, radio, segmented control, badge, tag, tooltip, separator, progress bar, spinner, breadcrumb.
- **Inputs:** text field with placeholder, clear button and validation state; search field; numeric field with **drag-to-scrub**, modifier keys for fine/coarse steps and unit suffixes; slider with filled track; dropdown with search; vector 2/3/4 editor with coloured axis labels and per-field reset; quaternion/Euler editor; colour picker (HSV, HDR, swatches); asset reference picker with thumbnail and drag-and-drop.
- **Containers:** property grid and collapsible sections with animated expand; tree rows with icons, visibility and lock toggles, rename in place, drag-reorder; list and grid with thumbnails; table with resizable columns; tab bar; toolbar; status bar; context menu; notification toasts; modal dialog; command palette (Ctrl+P).
- **Data views:** console with filters and colour-coded levels, profiler flame graph, line plots (frame time, physics energy), render graph view, texture/buffer inspector.
- **Viewport host:** the 3D view is a custom widget with overlays (stats, camera speed, gizmo toolbar, axis cube, demo controls). It claims input when hovered or captured, and otherwise lets the UI keep it.

## 6. Window chrome and docking

- **Borderless main window** with our own title bar (menu, project name, workspace switcher, window buttons), using SDL3 hit-testing for drag and resize, so the OS frame never shows.
- **Docking:** ImGui's docking provides splits, tabs and floating panels. We restyle tab bars, splitters, drop-target previews and panel headers through style and, where needed, small patches. Layouts save and restore as **named workspaces** (Scene, Physics, Lighting, Demo) per project.
- **Panels** have a consistent header (title, icon, overflow menu), optional toolbar row, and empty states with an icon and a hint instead of blank space.
- Multi-viewport (tearing panels into separate OS windows) is possible with ImGui's viewports feature and is a later option.

## 7. Motion

ImGui has no animation system, so `brezel::ui` adds a small one:

- An animation store keyed by `ImGuiID` holding springs and tweens, advanced once per frame and garbage collected when idle.
- Used for hover and press colour, toggle knobs, expanding sections, selection highlights, scroll inertia, toast slide-in, panel focus ring.
- Cheap by design: nothing animates unless a value is moving, and the UI goes back to near-zero cost when idle (the editor can then redraw only on events).

## 8. Editor integration

- **Reflection-driven inspector:** each reflected type maps to a widget (float to scrub field with range metadata, `vec3` to the coloured vector editor, enum to dropdown, `AssetRef<T>` to a thumbnail picker, arrays to reorderable lists). Field attributes (`Range`, `Tooltip`, `ReadOnly`, `Header`, `Colour`) become widget options.
- **Undo/redo:** every change emits a `SetProperty` command; slider drags coalesce into one command on release; multi-selection edits apply to all.
- **Prefab overrides:** overridden fields get a marker with revert and apply.
- **Demo panels:** each demo exposes a reflected parameter struct and gets a panel for free (sliders, toggles, reset, shoot, spawn).
- **Gizmos:** drawn by the engine's debug renderer (ImGuizmo-style, restyled with the axis colours), sharing the viewport input rules.

## 9. Rendering and performance

- **Start with the stock Vulkan backend**, then replace it with our own RHI-based backend that:
  - draws as a pass in the render graph (so it composites correctly with HDR, and can render to an offscreen texture for screenshots and thumbnails);
  - uses the bindless texture table so thumbnails and render targets are just indices;
  - supports premultiplied alpha, correct sRGB handling and our SDF shadow and gradient helpers.
- **Idle cost:** redraw on input, animation or a "dirty" event; vsync-paced otherwise.
- **Budget:** full editor UI under 1 ms CPU and 0.5 ms GPU at 1440p, tracked in Tracy.

## 10. Staged delivery

| Stage | Scope | Lands with |
|---|---|---|
| U0 | ImGui docking integrated with the stock backend; theme tokens to `ImGuiStyle`; custom fonts and icons; borderless window | M1 |
| U1 | `brezel::ui` wrappers: buttons, toggles, text and numeric fields, dropdown, tooltips, tabs; hot-reloaded theme | M1 to M2 |
| U2 | Property grid and vector/colour/asset editors from reflection; hierarchy tree; console; undo integration | M2 |
| U3 | Custom chrome, workspaces, dock restyling, viewport host with overlays, notifications, command palette | M2 to M3 |
| U4 | Animation store and polish pass; asset browser grid; profiler and render graph views | M3 to M5 |
| U5 | Own backend as a render graph pass; light and high-contrast themes; multi-viewport if wanted | M5 to M8 |

Rule: build a widget only when a real screen needs it. The first real consumer is the hierarchy and inspector in M2.

## 11. Scope note on in-game UI

ImGui is a good fit for tools, debug overlays and demo panels, and a poor fit for polished shipped-game UI (localisation, accessibility, controller navigation, art-directed visuals). If you later want to ship games with fancy UI, plan a separate retained-mode runtime UI; it is deliberately not part of this plan.

## 12. Testing

- A **widget gallery** screen showing every widget in every state; it is the style reference and the golden-image test target.
- Golden-image tests on a software Vulkan device for the gallery in dark and light themes at 100% and 150% scale.
- Scripted input tests for the custom widgets (scrub, rename in place, drag and drop, keyboard navigation) asserting emitted commands.
- Performance capture in CI for a heavy scene (thousands of hierarchy rows, large console).

## 13. Risks

| Risk | Mitigation |
|---|---|
| Still looks like ImGui | Own widgets, fonts, chrome and motion from U0 to U3; review against mock-ups, not against the defaults |
| ImGui upgrades break patches | Few patches, documented in `PATCHES.md`; pin versions; upgrade on a schedule |
| Docking styling is limited | Patch tab bar and splitter drawing; keep patches small and isolated |
| Direct `ImGui::` calls leak into editor code | Lint check in CI that fails on `ImGui::` outside `brezel::ui` |
| Text-heavy panels feel slow | Virtualised lists, cached layout, measured against the budget |
| Rendering polish eats time | Time-box the polish pass in U4; ship the functional editor first |

## 14. Decisions to record (ADRs)

1. Vendored fork or pinned submodule of ImGui, and how patches are managed.
2. UI font families and icon set.
3. Whether custom window chrome ships in the first editor release.
4. When to replace the stock backend with our own render graph pass.
5. A separate runtime UI for shipped games: yes or no, and when.
