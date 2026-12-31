# Brezel Engine: roadmap

A Hazel-style 3D engine with an editor, whose showcase is **demo mode** (real physics, real lighting). Every milestone ends with something that runs. Durations are relative sizes for one developer, not promises.

## M0: Foundation (2 to 3 weeks)
- Repo, CMake presets, vcpkg, CI on Windows and Linux, clang-format/tidy, LICENSE, README.
- `core` (log, assert, arenas, handles, math) and `platform` (SDL3 window, input, timer).
- **Done when:** an empty window opens on both OSes and CI is green.

## M1: First pixels (3 to 4 weeks)
- Small Vulkan RHI, DXC shader build with hot reload, fly camera.
- UI stage U0 (ImGui docking with a custom theme, fonts, icons and borderless window) and the start of U1 (see `ui.md`).
- A lit, textured glTF mesh.
- **Done when:** a glTF model spins on screen with a frame-time panel.

## M2: World and editor shell (5 to 7 weeks)
- Job system, reflection (macro version), serialisation.
- EnTT-backed `World`, transform hierarchy, scene save/load.
- Editor: viewport, hierarchy, inspector, console, gizmos, undo/redo, GPU picking.
- **Done when:** you can create entities, move them with gizmos, edit components in the inspector, save, and reload a scene.

## M3: Assets and lighting core (6 to 8 weeks)
- Asset manager with UUIDs and `.meta` files, file watching, glTF/texture/HDR/shader import.
- Render graph, clustered Forward+ with PBR, directional/point/spot lights, cascaded shadows, IBL, HDR, tonemapping, bloom, FXAA.
- Asset browser, drag-and-drop into the scene, material files, debug views.
- **Done when:** dragging a glTF scene into the editor shows it correctly lit and shadowed, compared against a reference viewer.

## M4: Play mode and physics v1 (5 to 6 weeks)
- Play-in-editor via world copy, fixed timestep with interpolation, input actions.
- `PhysicsWorld` interface with **Jolt**; rigid bodies, colliders, joints, queries, transform sync.
- Debug draw (contacts, AABBs, sleeping), time controls, mouse grab and shoot.
- **Done when:** a stack of boxes is built in the editor, played, and knocked over.

## M5: Demo mode v1 (3 to 4 weeks)
- Demo manifest, demo launcher in the player and editor, camera bookmarks, reflection-generated demo panels, presets, screenshot and GIF capture.
- First demos: stacking tower, pyramid, PBR material gallery, lighting playground.
- Native game module with hot reload.
- **Done when:** a stranger can run the player and flip through four demos.

## M6: Own physics solver (6 to 8 weeks)
- Broadphase tree, GJK/EPA or SAT, manifolds, islands, sequential-impulse solver with warm starting, friction, restitution, sleeping, continuous collision.
- Joints, Newton's cradle, ragdoll pile, domino run.
- Live backend switch (Jolt or own) with side-by-side stats; determinism and stability tests in CI.
- **Done when:** a pyramid stands and sleeps on the own solver and the cradle swings convincingly.

## M7: Advanced lighting (6 to 8 weeks)
- Point/spot shadows, SSAO/GTAO, TAA, SSR, volumetric fog.
- Headline feature: Vulkan ray tracing (shadows, reflections, path-traced reference) or a probe-grid GI.
- Cornell box demo and raster versus headline comparison in the UI.
- **Done when:** toggling raster and the headline mode in demo mode is clearly visible.

## M8: Scripting and animation (6 to 8 weeks)
- C# host (hostfxr or Coral), script components, generated bindings, hot reload.
- Skeletal animation, blending, state machine, audio (miniaudio), navmesh.
- **Done when:** a scripted character walks, jumps, and triggers physics in a demo.

## M9: Packaging and polish (4 to 6 weeks)
- Cooker and packer, VFS archives, `brezel` CLI (create, build, package), crash handling, Tracy everywhere, release preset.
- More demos (wrecking ball, destructible wall, optional XPBD cloth), articles in `docs/articles/`, demo video.
- **Done when:** `brezel package` produces a build that runs on a clean machine, and the full demo set runs from a fresh clone.

## Beyond (pick by need)
- D3D12 backend, macOS/Metal, material graph, terrain, particle fluids, vehicles, networking, plugin system, a 2D renderer.

## Working rules
- One ADR per irreversible decision, written when it is made.
- Raster is the default; ray tracing is optional and capability-checked.
- A milestone is not closed until its sample or demo runs from a clean build in CI where possible.
- New ideas go on a visible "not now" list, not into the current milestone.

## First 10 tasks
1. CMake skeleton, presets, vcpkg manifest.
2. CI for Windows (MSVC) and Linux (Clang and GCC).
3. `core`: logging, asserts, arena allocator, tests.
4. `platform`: SDL3 window and input.
5. ADR-001: conventions (units, handedness, reverse-Z, naming) and the licence.
6. Vulkan bring-up: instance, device, swapchain, clear colour.
7. Triangle through the DXC shader pipeline with hot reload.
8. `brezel_ui` U0: ImGui docking integrated, theme tokens applied, custom font and icons, a frame-time panel.
9. Load and draw a glTF model with a fly camera.
10. Define `World`, `PhysicsWorld` and `Demo` interfaces (headers only) so later work has a shape to fit.
