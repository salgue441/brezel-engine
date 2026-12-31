# ADR 0002: build system and dependency management

Status: accepted for M0 to M1, revisit before the dependency count grows.

## Decision

- **Build:** CMake 3.28+ with presets, Ninja generator, one target per module (`brezel_core`, `brezel_platform`, ...) with `brezel::` aliases.
- **Dependencies:** fetched with CMake `FetchContent`, pinned to release tags, in `cmake/Dependencies.cmake`. Currently SDL3 (`release-3.2.10`) and doctest (`v2.4.11`).

## Why not vcpkg yet

The architecture plan names vcpkg. For M0 there are two dependencies, and `FetchContent` needs nothing installed beyond git and CMake, which keeps the first build and CI simple. vcpkg manifest mode earns its keep once there are many dependencies with heavy builds (Vulkan memory allocator, fastgltf, Jolt, Tracy, EnTT, FreeType). Plan: move to a vcpkg manifest with a pinned baseline at the start of M1, when the RHI and glTF loading arrive.

## Consequences

- First configure needs network access and builds SDL3 from source (about a minute).
- Pinned tags are reproducible but not hash-verified; vcpkg's baseline gives that for free later.
