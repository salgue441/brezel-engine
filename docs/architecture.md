# Brezel Engine: architecture

Status: draft 0.3. Everything here is a proposal to argue with, not a commitment.

## 1. What this is

A modern C++ (C++23) **3D engine with an editor**, in the mould of Hazel (The Cherno), Unity and Unreal at a much smaller scale: an engine library, an editor application, scenes you build and save, a Play button, scripting, and packaged builds.

Its signature feature is **demo mode**: a curated set of scenes that show off real rigid-body physics and a real lighting engine, runnable from the editor or from a standalone player, with live-tweakable parameters. You do not have to make a game with it, but you can.

**Goals**
- Editor with viewport, hierarchy, inspector, asset browser, gizmos, undo/redo, scene save/load, play-in-editor.
- Data-oriented core (ECS, job system) and a reflection layer that drives inspector, serialisation, undo and scripting.
- 3D renderer with PBR, shadows, IBL and at least one headline lighting feature (ray tracing or real-time GI).
- Real physics: a Jolt backend first, then an own solver (stacking, friction, joints, sleeping, continuous collision) switchable at runtime.
- Demo mode with a scene library, interaction (grab, shoot, spawn), time controls and debug visualisation.
- Scripting (C#) and packaged game builds.
- Windows and Linux first.

**Non-goals (for now)**
- 2D renderer, mobile, consoles, web.
- Feature parity with Unity/Unreal (Nanite, Lumen, Niagara, Blueprints).
- Networking, terrain, a visual-scripting graph, a material node graph.

**Scope note.** This is a multi-year solo project if all of it ships. The roadmap orders work so every milestone produces something runnable, and the headline physics and lighting work lands before scripting and packaging.

## 2. Technology choices

| Area | Choice | Why |
|---|---|---|
| Language | C++23, exceptions off, RTTI off | `std::expected`, `std::span`; lean |
| Compilers | MSVC, Clang 18+, GCC 14+ | CI on all three |
| Build | CMake presets + Ninja, vcpkg manifest | Reproducible |
| Window/input | SDL3 | One API for all desktop platforms |
| Graphics | Vulkan 1.3 (dynamic rendering, sync2, bindless) behind an RHI | Needed for compute and ray tracing; RHI keeps D3D12 possible |
| Shaders | HLSL via DXC to SPIR-V | Tooling, hot reload |
| ECS | EnTT (as Hazel does), behind a thin `World` API | Saves months; revisit only if profiling demands |
| Math | glm behind `brezel::math` | Not the interesting part |
| Physics | Jolt first, own solver second, same `PhysicsWorld` interface | See section 7 |
| UI | Dear ImGui (docking) as the foundation, fully re-skinned and wrapped by `brezel::ui` (custom theme, widgets, fonts, chrome, motion) | Fast to build and solid input handling, without the default look; see `ui.md` |
| Scripting | C# via .NET `hostfxr` (Coral is an existing host library to evaluate) | Unity/Hazel-style scripts; see section 10 |
| Serialisation | Reflection-driven; YAML or JSON for scenes, binary for packaged data | Diffable source scenes |
| Model/texture loading | fastgltf, stb_image, KTX2 | |
| Profiling | Tracy (CPU and GPU) | |
| Tests | doctest; golden-image tests; physics determinism tests | |

## 3. Module structure

Dependencies point **down only**; enforce in CI.

```
 L6  apps         editor, player (runtime and demo mode), brezel CLI
 L5  gameplay     script host, built-in components, input actions, UI runtime
 L4  systems      render, physics, audio, animation
 L3  world        ECS world, scenes, prefabs, asset manager
 L2  runtime      jobs, reflection, serialisation, VFS, events
 L1  platform     window, input, filesystem, threads, time
 L0  core         memory, containers, math, log, assert, handles
```

Targets: `brezel_core`, `brezel_platform`, `brezel_runtime`, `brezel_world`, `brezel_assets`, `brezel_rhi`, `brezel_render`, `brezel_physics`, `brezel_audio`, `brezel_ui` (themed ImGui layer, see `ui.md`), `brezel_script`, `brezel_demos`, `brezel_editor`, `brezel_player`.

Rendering and physics never depend on each other. A sync system copies physics results into transforms, and a snapshot of render data is extracted from the world each frame.

## 4. Core and platform (L0, L1)

- Memory arenas with a per-frame arena; allocation tags for the profiler; no raw `new` in engine code.
- Generational handles instead of pointers for long-lived engine objects (safer for hot reload, serialisation and threading).
- `std::expected` errors, categorised logging, `BREZEL_ASSERT` and `BREZEL_VERIFY`.
- Conventions written once: right-handed, Y-up, metres, reverse-Z, column-major.
- Platform: SDL3 window, device-agnostic input actions, file watching, a virtual file system (loose folders in development, packed archives in shipping).

## 5. Runtime services (L2)

- **Job system:** work-stealing pool with `parallel_for` and dependencies. Used by physics, culling, animation and command recording.
- **Reflection:** drives inspector, serialisation, undo and script bindings. Start with registration macros; move to a libclang code generator when the macros become a burden (ADR).
- **Serialisation:** one visitor over reflection metadata with text and binary backends; versioned fields; stable UUIDs for cross-asset references.
- **Events:** typed, deferred message bus; no hidden global state.

## 6. World (L3)

- **ECS:** EnTT registry wrapped in `World`; components are plain reflected structs (`Transform`, `Relationship`, `MeshRenderer`, `Light`, `Camera`, `RigidBody`, `Collider`, `Script`, `Name`, `Id`).
- **Entities** have stable UUIDs for serialisation and scripting; hierarchy is a component, world matrices propagate in a system.
- **Scenes:** serialised world fragments, loadable additively.
- **Prefabs:** serialised sub-worlds; instances store only property **overrides**. Nested prefabs and variants come later but the format allows them.
- **Play mode:** the editor keeps an *edit world*; Play deep-copies it into a *runtime world* via serialisation. Stop discards the copy.
- **Asset manager:** UUID to asset, async loading, reference-counted `AssetRef<T>`, hot reload behind the handle. Assets sit in `Assets/` with `.meta` sidecars holding UUID and import settings. Early on it loads source files directly (glTF, PNG, HDR); a cooked cache and packed archives arrive in the packaging milestone, so the format is designed for it but not built yet.

## 7. Physics (L4), headline feature

A standalone library with no rendering dependency, testable headless and deterministic.

**Interface:** `PhysicsWorld` with `create_body`, `add_collider`, `add_joint`, `step(dt)`, queries (ray, overlap, sweep), and a transform sync system. Backends: `JoltBackend` and `BrezelBackend`, switchable from the UI.

**Own solver pipeline**
1. Broadphase: dynamic AABB tree, pair finding in parallel.
2. Narrowphase: sphere/capsule/box, then convex hull (GJK + EPA or SAT); manifolds up to 4 points with persistent IDs for warm starting.
3. Islands via union-find: parallel solving and sleeping.
4. Solver: sequential impulses with warm starting, Coulomb friction, restitution with a velocity threshold, substepping ("soft step" style) for stable stacks.
5. Integration: semi-implicit Euler, quaternion orientation, gyroscopic term.
6. Continuous collision for fast thin objects.
7. Sleeping when an island stays slow long enough.

**Joints:** distance, ball-and-socket, hinge, slider, fixed, with limits and motors (ragdolls, chains, Newton's cradle).
**Later:** XPBD cloth/soft bodies, particle fluids, vehicles, destructibles.
**Fixed timestep** with interpolation of rendered transforms; pause, single-step and time scale are first-class.
**Debug draw:** contacts, normals, impulses, AABBs and broadphase tree, islands coloured, sleeping bodies tinted, solver energy graph.

## 8. Rendering and lighting (L4), headline feature

1. **RHI:** thin Vulkan layer (device, swapchain, buffers, images, pipelines, command lists, bindless table, VMA, timeline semaphores).
2. **Render graph:** passes declare resources; the graph inserts barriers, aliases transients and culls unused passes. It also lets the editor display every intermediate buffer.
3. **Frame structure:** the renderer reads a **render snapshot** extracted from the world so frame N+1 simulates while N renders.
4. **Pipeline (in delivery order):**
   - Clustered Forward+ with PBR (metallic-roughness, GGX, Smith, multi-scatter energy compensation); glTF materials.
   - Directional, point and spot lights; cascaded shadow maps, then point/spot shadows with PCF/PCSS.
   - Image-based lighting from HDRIs (irradiance, prefiltered specular, BRDF LUT).
   - HDR pipeline, auto-exposure, tonemapping (ACES or AgX), bloom, FXAA then TAA.
   - SSAO/GTAO, screen-space reflections, volumetric fog.
5. **Headline lighting feature (choose one first):** Vulkan hardware ray tracing (shadows, reflections, AO, plus a path-traced reference mode) **or** real-time GI via a probe grid. Raster stays the default and the fallback.
6. **Materials:** parameter blocks plus shader permutations defined in files; a node graph is out of scope.
7. **Debug views:** albedo, normals, roughness, depth, cascades, light clusters, overdraw, AO only, GI only, wireframe.

## 9. Demo mode

A first-class feature, not a hack.

- **Demo scenes** live in a `Demos/` project as ordinary scenes: stacking tower, pyramid, Newton's cradle, ragdoll pile, domino run, wrecking ball, destructible wall, PBR material gallery, lighting playground, Cornell box.
- **Demo manifest** (name, description, camera bookmarks, tweakable parameters, recommended settings) is a small file next to each scene; a demo-specific `brezel_ui` panel is generated from reflection.
- **Player in demo mode:** a launcher with thumbnails; free and orbit cameras; mouse **grab** spring, **shoot** a ball, **spawn** a box; pause, single-step, slow motion; physics backend switch (Jolt or own) and renderer mode switch (raster or ray traced); profiler, render graph and physics stats overlays; screenshot and GIF capture.
- **Presets:** save and restore parameter sets as JSON for repeatable comparisons and videos.
- The same demo runs inside the editor, so you can open a demo and edit it live.

## 10. Scripting and gameplay (L5)

- **Stage 1: native gameplay** in a game module DLL with hot reload (unload, rebuild, reload, restore serialised state). Cheap, proves the architecture, and enough to build demos.
- **Stage 2: C# scripting** via .NET `hostfxr` (or Coral): scripts are components, managed bindings generated from reflection metadata, hot reload through collectible assembly load contexts. This is the Hazel and Unity experience and a large investment, so it comes after physics and lighting.
- Gameplay framework: components and systems API, input actions, timers, navigation mesh (Recast/Detour) later, UI runtime (immediate first), audio via miniaudio.
- Animation: skeleton and clip assets, job-based sampling and blending, then a state machine, then IK.

## 11. Editor (L6)

- Separate executable linking the engine as a library: "the engine plus tools".
- **Panels:** viewport (scene and game), hierarchy, inspector (from reflection), asset browser, console, profiler, render and physics debug, project settings, demo launcher.
- **Systems:** undo/redo as a command stack on reflected properties, selection, transform gizmos, drag-and-drop asset references, multi-object editing, prefab override UI, viewport picking (GPU ID buffer).
- **Project model:** a folder with `Assets/`, `Library/` (cache, git-ignored), `ProjectSettings/`, `.brezelproject`.
- **Extension points:** custom inspectors, importers and menu commands as plug-ins.

## 12. Build, tooling and delivery

- CMake presets: `dev-debug`, `dev-release`, `asan`, `tsan`, `shipping`.
- CI (GitHub Actions): build and test on Windows and Linux; clang-format; clang-tidy; sanitizer jobs; headless golden-image tests (lavapipe); physics determinism and stacking-stability tests.
- `brezel` CLI: create project, build, cook, package.
- Packaging: player executable, cooked data archives, game module, optional demo launcher.
- Docs: this folder, ADRs in `docs/adr/`, and `docs/articles/` explaining how the solver and lighting pipeline work.

## 13. Cross-cutting concerns

- **Threading:** main thread (platform and frame orchestration), worker pool (all jobs), render thread (submission), IO/streaming thread. No engine state is touched off its owning thread without a declared job dependency.
- **Determinism:** fixed-step simulation, seeded RNG per world, stable iteration order.
- **Versioning:** every serialised format carries a version with explicit migrations.
- **Hot reload:** shaders, textures, materials, scenes, then native modules and scripts.
- **Quality:** warnings as errors; a feature is not done without a test or a stated reason.

## 14. Repository layout

```
brezel-engine/
  CMakeLists.txt  CMakePresets.json  vcpkg.json  LICENSE  README.md
  engine/   core platform runtime world assets rhi render physics audio script
  editor/
  player/
  demos/    (demo projects: scenes, manifests, thumbnails)
  tools/    reflect/ cooker/ cli/
  samples/  01_triangle/ 02_pbr_viewer/ 03_physics_sandbox/
  tests/
  docs/     architecture.md roadmap.md adr/ articles/
```

## 15. Principal risks

| Risk | Mitigation |
|---|---|
| Scope: this is Hazel-sized plus a physics engine | Strict milestone order; headline physics and lighting before scripting and packaging; "not now" list |
| Own physics solver instability | Jolt first behind the same interface; determinism tests; rich debug draw from the start |
| RHI abstraction leaks | Keep it small; add a D3D12 backend only if a need appears |
| Ray tracing needs specific GPUs | Raster is the default; RT is capability-checked |
| Reflection tooling time sink | Macros first, codegen later behind the same API |
| Editor built too late | Editor shell in M2 so every later feature is born editable |
| Solo burnout | Small public milestones, a working demo each time, a changelog |

## 16. Decisions to record early (ADRs)

1. EnTT versus a custom ECS (current choice: EnTT).
2. Reflection by macros first, or codegen from the start.
3. glm or own math.
4. C# scripting: raw hostfxr or Coral; or Lua instead.
5. Headline lighting feature: ray tracing or probe-grid GI first.
6. Own solver timing relative to the editor (current plan: after the editor shell and Jolt).
7. Licence (MIT or Apache-2.0).
