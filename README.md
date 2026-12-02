# 2D black hole simulator

<!-- TODO: project icon -->

A 2D black hole visualization: light rays are traced through Schwarzschild spacetime and drawn in real time
with modern OpenGL. You can watch rays fall into the black hole, wind around the photon sphere and bend on
their way past it, and build your own scenes in the built-in editor without touching code.

![Gravitational lensing: light from a star reaches the observer along several paths](docs/media/demo.gif)

## Features

- **Real physics.** Each ray follows a light-like geodesic of the Schwarzschild metric. Distances are in
  Schwarzschild radii (`rs`): rays with an impact parameter below `3√3/2 rs` are captured, rays near the photon
  sphere (`1.5 rs`) can circle the black hole before escaping.
- **Stable integrator.** A symplectic Velocity Verlet step conserves the angular momentum of each ray exactly,
  so orbits near the photon sphere do not drift. `integrator_benchmark` compares it with RK4 and naive Verlet.
- **Scenarios.** Scenes are plain TOML files in `scenarios/`: emitters (cones and lines of rays fired on a
  schedule) and text labels. Six ready-made scenarios are included, among them `gravitational_lensing`, which
  shows a star seen by an observer along several paths at once.
- **Live editing.** Scenes, ray styles and settings are edited in the app and applied to the running
  simulation immediately, without a restart.
- **Time control.** Pause, step forward and back one frame at a time, or jump to any frame.

## Getting started

### Dependencies

| Library    | Purpose                               | Comes from        |
|------------|---------------------------------------|-------------------|
| OpenGL 3.3 | Graphics API for rendering            | system            |
| GLFW       | Creates windows and handles input     | system            |
| GLEW       | Loads modern OpenGL functions         | system            |
| GLM        | Math library for vectors and matrices | system            |
| Dear ImGui | User interface                        | fetched by CMake  |
| toml++     | Reading and writing data files        | fetched by CMake  |
| Catch2     | Unit tests                            | fetched by CMake  |

You also need a C++23 compiler (GCC 13+) and CMake 4.4 or newer.

### Setup (Debian/Ubuntu, WSL)

Install the system packages (the script uses `sudo` when it is not run as root):

```bash
./prepare.sh
```

Build and run:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/blackhole_simulator
```

On Windows the app runs inside WSL 2: WSLg shows its window on the Windows desktop.

`blackhole_simulator` takes an optional data root, a folder with `config/` and `scenarios/`; by default it uses
the source folder. Other targets:

```bash
./build/tests                   # unit tests (Catch2)
./build/integrator_benchmark    # integrator comparison, meaningful only in a Release build
```

## User guide

The window shows the simulation with three panels on top of it:

- **Statistics** (top left): FPS, frame time, current step, simulation time and the number of live rays.
- **Controls**: the scenario, time control and messages.
- **Editor**: three tabs, *Scene*, *Styles* and *Settings*.

The Controls and Editor panels can be moved, resized and collapsed; their layout and the window size are remembered between runs.

### Settings and control panel

<!-- TODO: screenshot of the Controls panel with numbered marks -->

| Control                           | Hotkey             | What it does                                                    |
|-----------------------------------|--------------------|-----------------------------------------------------------------|
| Scenario list                     |                    | Switches to another scenario from `scenarios/`                  |
| **New...**                        |                    | Creates an empty scenario                                       |
| **Restart**                       | `R`                | Starts the scenario from the beginning, keeping unsaved edits   |
| **Reset and restart**             | `Shift+R`          | Discards unsaved edits, reloads the files and restarts          |
| **Clear**                         | `C`                | Removes all rays on screen; emitters keep firing                |
| **Pause / Resume**                | `Space`            | Stops or resumes time                                           |
| **◀ Step / Step ▶**               | `←` / `→`          | One simulation step back or forward; hold the key to keep going |
| **Frame** + **Go**                |                    | Jumps to the given step                                         |
| Save the current editor tab       | `Ctrl+S`           |                                                                 |
| Save all tabs                     | `Ctrl+Shift+S`     |                                                                 |

Below the buttons the panel lists errors and warnings, such as a broken data file or a style that does not
exist. The app does not stop on bad data: it shows what is wrong and keeps running.

The **Settings** tab of the editor holds the global settings from `config/settings.toml`:

| Field                       | Meaning                                                                    |
|-----------------------------|----------------------------------------------------------------------------|
| Half width, Half height     | The area that is always visible, in `rs` from the black hole              |
| Max distance                | Rays farther than this are considered escaped and removed                 |
| dlambda                     | Integration step; smaller is more precise and slower                      |
| Steps per second            | Simulation speed                                                          |
| Max rays                    | Safety limit on the number of live rays                                   |
| Stars                       | Number of background stars                                                |
| Default scenario            | The scenario opened at start                                              |

Changing `dlambda` can noticeably change the paths of rays near the photon sphere: they are very sensitive to
the step size.

### Scene Editor

<!-- TODO: screenshot of the Scene tab with numbered marks -->

The **Scene** tab edits the current scenario. A tab title gets a `*` while it has unsaved changes.

1. Create a scenario with **New** on the control panel, or pick an existing one.
2. Add an emitter with **+ Emitter** and expand its header. An emitter is one of:
   - **Cone**: rays from one **Position**, spread evenly over **Spread** around **Angle**
     (or towards an **Aim point**, with *Aim at a point*);
   - **Line**: rays from evenly spaced points between **From** and **To**, all in one **Direction**.
3. Set how many **Rays** it fires, when it fires first (**Start, s**) and, with **Repeat**, how often it fires
   again (**Period, s**).
4. Choose a **Style** for its rays. **Own marker** shows or hides the emitter's marker on screen.
5. Add text with **+ Label** for the things worth pointing at.
6. Save with **Save** or `Ctrl+S`; **Save as...** writes the scenario under a new name.

Right-click an emitter or label header to duplicate or remove it. Edits take effect at once; press `R` to see
the scenario from its start.

### Style Editor

<!-- TODO: screenshot of the Styles tab with numbered marks -->

A style says how the rays of an emitter look:

| Field              | Meaning                                                                         |
|--------------------|---------------------------------------------------------------------------------|
| Trail color (from) | Trail color where the ray is still straight                                     |
| Trail color (to)   | Trail color where the ray has been bent by π; colors in between are blended     |
| Head color         | Color of the ray's head                                                         |
| Width              | Line width in pixels                                                            |
| Fade               | Time after which a trail point disappears; off keeps the whole trail            |

Styles come in two kinds:

- **Shared** styles live in `config/styles.toml` and are available to every scenario.
- **Scenario** styles are saved in the scenario file. A scenario style overrides a shared one with the same
  name.

Create them with **+ Scenario style** and **+ Shared style**. Click the name field to rename a style; the
buttons under a style (or the right-click menu of its header) copy or move it between the scenario and the
shared file, or remove it.

## License

This project is licensed under the [MIT License](LICENSE).
