# Brezel Engine: implementation steps

The roadmap's milestones broken into steps small enough to finish and commit one at a time. Status is updated as work lands. `[x]` done, `[~]` in progress, `[ ]` not started.

## M0: Foundation
- [x] 0.1 Repo skeleton: CMake (C++23), presets, `.clang-format`, `.gitignore`, LICENSE, README
- [x] 0.2 `core`: assert, logging, error type (`std::expected`), types and handles, arena allocator, tests
- [x] 0.3 `platform`: SDL3 window, event queue (keyboard, mouse, resize, close), frame clock
- [x] 0.8 `platform`: polled input state and action mapping (needed by the fly camera in M1)
- [x] 0.4 `sandbox` app: opens a window, logs events, clean shutdown
- [x] 0.5 CI: Windows (MSVC), Linux (Clang, GCC), build and test
- [x] 0.6 ADR-001 (conventions) and ADR-002 (build and dependency management)
- [x] 0.7 Git workflow (`docs/workflow.md`) and commit-msg hook

## M1: First pixels
- [x] 1.1 RHI: Vulkan instance, device, queues, validation layers (layer support is coded but untested: the validation layer is not installed on the dev machine)
- [x] 1.2 Swapchain, frame loop, clear colour, resize handling (two frames in flight; resize and minimise paths are coded but were not exercised by an automated test, and validation is off on the dev machine)
- [x] 1.3 Buffers, images, VMA, upload path (verified on the GPU by `sandbox --rhi-selftest`; CI has no GPU, so it only checks that this builds; image upload comes with textures in M2)
- [x] 1.4 DXC shader compile and shader hot reload (compiled at run time by the fetched official DXC; precompiling to .spv for shipping builds is deferred; hot reload watches only the shader file, not its includes)
- [x] 1.5 Triangle, then indexed mesh with depth buffer (reverse-Z) (went straight to indexed meshes: cubes and a plane, lit by one directional light through push constants; checked by a captured frame from `sandbox --screenshot`)
- [x] 1.6 glTF loading, basic lit material, fly camera (tinygltf rather than fastgltf, for a simpler build; materials are a base colour only, textures arrive with the material system in M2; the camera is in `engine/scene`, hold the right mouse button to look)
- [x] 1.7 UI U0: ImGui docking with stock backend, theme tokens, custom font and icons, frame-time panel (`engine/ui`; the borderless window from the U0 plan and hot-reloaded `theme.json` are not done yet: tokens are a C++ struct for now, and the window keeps its OS frame)

## M2: World and editor shell
- [x] 2.1 Job system (one shared queue, waiting threads run jobs; per-thread queues with stealing only if a profile asks for it)
- [x] 2.2 Reflection (macros and a builder) and serialisation (JSON text; enums by name, attributes for the inspector; components are created by name in 2.3)
- [x] 2.3 `World` (EnTT), transforms and hierarchy (Name, Transform, Relationship; stable root order; reparenting can keep the world transform)
- [x] 2.4 Scene save and load (JSON, components by reflected name, atomic file writes, a failed load leaves the world untouched)
- [x] 2.5 Editor app: dock layout, viewport host, hierarchy, inspector, console (`apps/editor`, panels in `engine/editor`; the scene renders into an offscreen image shown in the viewport panel; the inspector is driven by reflection; selection is a tint until gizmos and picking in 2.6; scenes save and load by typing a path, file dialogs come later)
- [ ] 2.6 Gizmos, GPU picking, undo and redo
- [ ] 2.7 UI U1 to U3: `brezel::ui` widgets, property grid, workspaces

## M3: Assets and lighting core
- [ ] 3.1 Asset manager, UUIDs, `.meta`, file watching
- [ ] 3.2 Render graph
- [ ] 3.3 Clustered Forward+ and PBR
- [ ] 3.4 Lights and cascaded shadow maps
- [ ] 3.5 IBL and HDR pipeline (tonemap, bloom, FXAA)
- [ ] 3.6 Asset browser, drag and drop, material files, debug views

## M4: Play mode and physics v1
- [ ] 4.1 Play-in-editor (world copy), fixed timestep with interpolation
- [ ] 4.2 `PhysicsWorld` interface and Jolt backend
- [ ] 4.3 Rigid body, collider and joint components, transform sync
- [ ] 4.4 Debug draw, time controls, grab and shoot

## M5: Demo mode v1
- [ ] 5.1 Demo manifest, launcher, camera bookmarks
- [ ] 5.2 Reflection-generated demo panels, presets, capture
- [ ] 5.3 First demos: stacking tower, pyramid, material gallery, lighting playground
- [ ] 5.4 Native game module with hot reload

## M6 to M9
Own physics solver, advanced lighting, scripting and animation, packaging and polish: see `roadmap.md`. Each gets broken into steps when the previous milestone closes.
