# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

2D black hole visualisation: light rays traced through Schwarzschild spacetime, drawn with OpenGL 3.3 core
(4x MSAA) and a Dear ImGui UI. C++23, CMake 4.4+, GCC 13+.

## Build and test

The project is built on Linux / WSL (the `cmake-build-*-wsl` folders are CLion's WSL profiles). System
packages come from `./prepare.sh` (Debian/Ubuntu, uses sudo). toml++, Dear ImGui and Catch2 are fetched by
CMake `FetchContent`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build                                  # app, tests, benchmark
./build/blackhole_simulator [data_root]              # data_root holds config/ and scenarios/; defaults to the source dir
./build/tests                                        # all Catch2 tests (also: ctest --test-dir build)
./build/tests "test case name"                       # one test case; "[tag]" for a tag, --list-tests to list
```

`integrator_benchmark` compares the ray integrators (RK4, naive Verlet, the Velocity Verlet in use); build it in
Release or its timings are meaningless.

New source or test files must be added to the explicit lists in `CMakeLists.txt` (no globbing).

## Architecture

Includes are relative to `src/` (`#include "core/ray.h"`). Each layer is its own CMake target, and the split
exists so everything but drawing can be tested without a window:

- `blackhole_core` (`src/core`) — glm only, never GL/GLFW/TOML. `PhysicsModule` (Schwarzschild radial
  acceleration + symplectic Velocity Verlet step; the acceleration depends on `r` only, which is what keeps the
  integrator symplectic and `L` exactly conserved), `Ray`, emitters, `FixedStepClock`, and `Simulation`, which
  owns the rays and advances them in fixed steps, firing scene emitters on their schedule. `SceneDescription`,
  `Settings` and styles are plain data structs here.
- `blackhole_io` (`src/toml`, `src/config`, `src/scene`) — TOML reading/writing of `config/settings.toml`,
  `config/styles.toml` and `scenarios/*.toml`. `toml_schema` describes fields generically; errors are `IoError`
  values, formatted with `formatError`, not exceptions. `BLACKHOLE_DATA_DIR` (set by CMake to the source dir) is
  the default data root.
- `blackhole_view` (`src/view/trail_color`, `view_fit`) — GL-free view math, testable.
- `blackhole_app` (`src/ui/app_controller`, `document.h`) — `AppController`: GL/ImGui-free application logic.
  Owns the `Simulation`, picks scenarios, controls time (pause, step, seek = restart + replay to a step), and holds
  three `Document<T>`s (scenario, styles, settings), each with `data`/`saved` for dirty tracking. Never throws on
  bad data files: problems go to `configErrors()`, `lastError()`, `warnings()`. Edits reach the running simulation
  live via `Simulation::setScene`/`setSettings` without restarting.
- Executable only (not tested): `src/render` (`RenderEngine`: GLFW window, shader program, thick lines/dashes
  built from triangles rather than `glLineWidth`), `src/view/scene_renderer` and `starfield`, and the ImGui side
  of `src/ui` (overlay, control panel, editor panel, hotkeys, `UiState`). `src/app/main.cpp` is the frame loop
  wiring these together; it rebuilds `SceneRenderer` when stars/world settings change.

Data model notes:
- Styles live in `config/styles.toml` (shared) and optionally in a scenario's own `[styles.<name>]`, which
  overrides a shared one of the same name. Emitters reference styles by name.
- Per-machine UI state lives in `config/local/` (gitignored, written by the app): `window.toml` (window size
  of the last run, saved on exit; `[window]` in `settings.toml` is only the first-run size) and `imgui.ini`.
- Times in data files are strings like `"3s"` / `"500ms"`; the simulation works in steps
  (`steps_per_second`, `dlambda` from settings).
- Ray capture thresholds are very sensitive to `dlambda` and float precision (see `scenarios/classic.toml`);
  physics changes can shift scenario behaviour and the data-file tests (`tests/scene/test_data_files.cpp`).

Tests use `tests/temp_data.h` (`TestSupport`) for temporary data roots.

## Conventions

- Tabs for indentation; namespaces are `XxxModule` (`SimulationModule`, `SceneModule`, `UiModule`, ...),
  members `m_name`.
- Files start with a `// Created by ... on <date>.` header; files written with Claude add
  `// Co-Authored-By: Claude Opus 5.5`.
- Commit subjects are `Area: summary` (`Render:`, `Editor:`, `UI:`, `Scenario:` ...). Formatting-only commits
  go into `.git-blame-ignore-revs`.
- UI texts and code comments are in English (some older comments in `config/settings.toml` are Russian).
