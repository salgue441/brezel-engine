# ADR 0002: build system and dependency management

Status: accepted. Amended at the end of M1: the move to vcpkg is deferred (see "Update after M1").

## Decision

- **Build:** CMake 3.28+ with presets, Ninja generator, one target per module (`brezel_core`, `brezel_platform`, ...) with `brezel::` aliases.
- **Dependencies:** fetched with CMake `FetchContent`, pinned to release tags, in `cmake/Dependencies.cmake`.

## Why not vcpkg yet

The architecture plan names vcpkg. `FetchContent` needs nothing installed beyond git and CMake, which keeps the first build and CI simple. vcpkg manifest mode earns its keep once there are many dependencies with heavy builds (Jolt, Tracy, EnTT, FreeType). The original plan was to move at the start of M1.

## Update after M1

M1 added Vulkan-Headers, volk, Vulkan Memory Allocator, GLM, tinygltf, Dear ImGui (docking) and the official DXC release to SDL3 and doctest. All of them are header-only, small, or downloaded as binaries, so `FetchContent` held up and CI stayed fast. The move to vcpkg is therefore deferred to the point where a dependency with a heavy build arrives (most likely Jolt in M3); revisit then.

How each is brought in:

- **Compiled from source as part of the build:** SDL3, volk, tinygltf, doctest.
- **Downloaded only, compiled by our own CMake target (third-party code stays out of our warning level):** Dear ImGui, Vulkan Memory Allocator. Their `CMakeLists.txt` is skipped with a bogus `SOURCE_SUBDIR`.
- **Downloaded binary:** DXC. The Windows SDK's `dxc` has no SPIR-V output, so the official release is fetched; `BREZEL_FETCH_DXC=OFF` or `BREZEL_DXC=<path>` overrides it.
- **Header-only with `SYSTEM` include paths:** GLM.

## Consequences

- First configure needs network access and builds SDL3 from source (about a minute), and downloads DXC (about 30 MB on Windows).
- Pinned tags are reproducible but not hash-verified; vcpkg's baseline would give that for free later.
- Fonts (Inter, Phosphor) and the sample model are committed to `assets/` with their licences next to them.
