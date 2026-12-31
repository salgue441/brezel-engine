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
build/dev-debug/bin/sandbox        # opens a window; Esc to quit
```

On Windows, run from a "x64 Native Tools" prompt (or any shell where `cl` is on the path).

On Linux, SDL3 needs its usual development packages (X11 or Wayland, ALSA or PulseAudio, udev); see `.github/workflows/ci.yml` for the list.

## Layout

```
engine/core        memory, logging, errors, handles
engine/platform    window, events, frame clock (SDL3)
apps/sandbox       smoke-test application
tests/             doctest unit tests
docs/              plan and decision records
```

## Licence

MIT, see `LICENSE`.
