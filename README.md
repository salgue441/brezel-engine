# Brezel Engine

A modern C++23 3D engine with an editor, built around a **demo mode** that shows off real rigid-body physics and a real lighting engine. Early days: see `docs/` for the plan.

- [Architecture](docs/architecture.md)
- [UI design](docs/ui.md)
- [Roadmap](docs/roadmap.md)
- [Implementation steps](docs/steps.md) (current status)
- [Git workflow](docs/workflow.md)

## Building

Requirements: CMake 3.28+, Ninja, a C++23 compiler (MSVC 19.40+, GCC 14+, or Clang 18+ with libc++; Clang with libstdc++ needs Clang 19+), and git (dependencies are fetched at configure time).

```
cmake --preset dev-debug
cmake --build --preset dev-debug
ctest --preset dev-debug
build/dev-debug/bin/sandbox        # a lit scene with a fly camera and a performance panel; Esc to quit
```

Sandbox controls: hold the right mouse button and move the mouse to look, `WASD` to move, `Q` and `E` to go down and up, `Shift` to go faster. Useful flags: `--frames N` exits after N frames, `--screenshot FILE.bmp` saves the last frame, `--rhi-selftest` checks buffers, images and shader hot reload on the GPU. Edit `assets/shaders/mesh.hlsl` while it runs and the shader reloads.

The editor is `build/dev-debug/bin/editor`. It opens with a hierarchy on the left, the viewport in the middle, the inspector on the right and the console below. Select an entity in the hierarchy to edit its components, drag entities onto each other to reparent them, right-click for more, and hold the right mouse button over the viewport to fly (`WASD`, `Q`/`E`, `Shift`). File > Save scene writes the path in the menu (default `scene.brezel.json`). Flags: `--scene FILE` opens a scene, `--select NAME` selects an entity, plus `--frames` and `--screenshot` as above.

The sandbox and the editor need a Vulkan 1.3 GPU. CI has none, so it only checks that everything builds and that the unit tests pass.

On Windows, run from a "x64 Native Tools" prompt (or any shell where `cl` is on the path).

On Linux, SDL3 needs its usual development packages (X11 or Wayland, ALSA or PulseAudio, udev); see `.github/workflows/ci.yml` for the list.

## Layout

```
engine/core        memory, logging, errors, handles, math
engine/platform    window, input, events, frame clock, process launching (SDL3)
engine/rhi         Vulkan: device, swapchain, buffers, images, pipelines, meshes, HLSL shaders with hot reload
engine/scene       fly camera
engine/reflect     type descriptions and JSON serialisation
engine/world       entities, transforms, hierarchy, scene files
engine/assets      glTF loading
engine/ui          Dear ImGui docking with our theme, fonts and icons
engine/editor      editor panels: hierarchy, inspector, console, viewport
apps/editor        the editor
apps/sandbox       small demo used to exercise the renderer
assets/            shaders, fonts, sample models
tests/             doctest unit tests
docs/              plan and decision records
```

## Licence

MIT, see `LICENSE`.
