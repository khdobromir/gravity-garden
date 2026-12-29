# Gravity Garden

A small, native orbital drawing instrument. Plant masses, give them a velocity, then let gravity draw on an almost-black canvas. No accounts, online services or audio. The first playable version opens with **Corolla**, five pastel ellipses whose common focus is a moving, massive star. The trails visible at launch are integrated trajectories, not a background image.

![Corolla, the first study, rendered by the native application](docs/corolla.png)

## Build and play on Linux

You need a C and C++23 compiler, CMake 3.24+, a build tool, desktop OpenGL 3.3, X11 development headers, and a working X11 or XWayland display. GCC 14.2 was used for verification. The default build downloads and checks the SHA-256 of raylib 5.5 at commit `c1ab645ca298a2801097931d1079b10ff7eb9df8`. Both small UI font subsets are compiled into the executable; no asset directory is needed at runtime.

On Arch/Omarchy the build prerequisites include `base-devel cmake libglvnd libx11 libxrandr libxinerama libxcursor libxi`. On Debian/Ubuntu the corresponding packages include `build-essential cmake libgl1-mesa-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev`. Use a compiler recent enough to accept C++23. No system-installed raylib is required.

```sh
git clone https://github.com/khdobromir/gravity-garden.git
cd gravity-garden
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/gravity-garden
```

With a local copy of that raylib revision, pass `-DFETCHCONTENT_SOURCE_DIR_RAYLIB=/absolute/path/to/raylib` at configure time to build offline. The physics-only tests need neither raylib, a download, nor a display:

```sh
cmake -S . -B build-core -DGARDEN_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --parallel 2
ctest --test-dir build-core --output-on-failure
```

## Your first drawing

The game opens in a monitor-sized, resizable window and asks the window manager to maximize it. Press **F11** for borderless mode; press it again to return. Press **Space** to hold time. Drag **from an empty spot in the direction you want the new body to travel**. A longer drag gives it a larger velocity; the arrow shows the direction and speed before you release. A click without a drag plants a stationary mass. Press Space again to watch. Try a sideways launch near the star rather than aiming at its centre. Choose Star or Planet (T/P) before planting. A star is a massive moving body, not a fixed point. If the drawing escapes, F fits the current system and pauses time; Original restores the last named study.

| Gesture | Result |
| --- | --- |
| Left drag empty space | Plant a body and set its launch velocity. The simulation holds still while dragging. |
| Click a body / V or Alt + drag | Select without altering velocity / explicitly replace its velocity. Shift-drag moves it instead. |
| T / P or Star / Planet | Choose the next planting mass: 160 or 1. Both are dynamic bodies. |
| `[` / `]` | Decrease / increase selected mass, or the next planting mass if nothing is selected. |
| `M` | Cycle mass presets: 0.08, 1, 12, 160. Esc deselects or cancels an active drag. |
| Right drag / wheel / `F` | Pan / zoom under the pointer / fit current bodies and pause. If extremely dispersed, fit focuses on the selected body or largest mass. |
| Space / `-` / `+` | Pause or resume / change speed (¼× to 4×); footer controls are clickable too. |
| Delete or Backspace / `U` | Remove selected body / undo the most recent committed edit and pause. |
| `R` | Return to your most recently edited arrangement and fit; unedited studies return to their starting composition. |
| Shift + R / Original | Restore last named study even after custom editing or clearing. |
| `1` / `2` / `3` | Load Corolla, Doublet or Figure eight. Loading a new study replaces the current canvas. |
| `N` | Start a blank, paused plate; U can restore the previous scene. |
| `H` / Tab / F11 / `Q` | Open the field guide / hide or restore the UI / toggle borderless / quit. |

## Physical and visual rules

- All bodies exert mutual gravity; ink color and on-screen radius do not affect the force. The solver uses double precision, normalized units (`G=6`) and kick–drift–kick leapfrog at a constant 1/240 simulated second. The pairwise accelerations derive from the same softened potential used by the energy test.
- Bodies are softened point masses (`epsilon=0.65`), not colliding disks: close bodies pass through; no merging, bounce or singular force. This is a drawing instrument, not an astrophysics package.
- Up to 24 masses; mass range 0.05–512, gesture speed limited to 60. A frame consumes at most 0.2 s of real time (192 physics steps at 4×). Long stalls slow simulated time instead of creating an unbounded catch-up loop. Invalid numerical updates are rejected before state is committed.
- Each body retains at most 960 samples taken at 30 Hz of simulated time, independent of render FPS. Soft-edged, fixed-pixel-width ink ribbons are reprojected from world space: zooming and panning do not drag the past across the screen. Moving a body starts a new trace. Undo and edited resets restore positions and velocities, not old ink. No unbounded painting buffer.
- The three studies include a physically simulated lead-in so their structure is visible immediately. Doublet uses two orbiting stars; Figure eight starts from a scaled equal-mass choreography under the game's softened force, not an exact perpetual solution.

## Checks and boundaries

The core test checks six-period orbit closure and relative energy drift, unequal-mass momentum balance, equivalent steps at 30/60 frame partitions, overlapping and near-colliding bodies, invalid input, body/trace caps, trail discontinuities and all preset initializations.

The desktop client and core tests were built in Release on Debian 13 x86-64. The screenshot above is a real 1280×800 frame drawn by the game with Mesa llvmpipe, **not a mockup or a benchmark**. For an optional offscreen smoke test on Linux, install a system GLFW 3.4 with its Null backend and the OSMesa runtime (Debian: `libglfw3-dev libosmesa6`):

```sh
cmake -S . -B build-offscreen -DUSE_EXTERNAL_GLFW=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-offscreen --parallel 2
./build-offscreen/gravity-garden --render-check corolla.png
```

The embedded raylib GLFW backend does not provide this offscreen mode; it is for the regular desktop build. During development, scripted inputs also exercised planting, selecting, mass editing, removal/undo, reset, guide, hidden UI, presets and playback speed in the software-rendered client. An interactive X11/Wayland session, physical mouse, Windows, and performance on the owner's laptop were **not** verified. There is no save/load, puzzle campaign or production release package yet. See [DESIGN.md](DESIGN.md) for scope.

## Typeface notes

The title and controls use ASCII subsets of Cormorant Garamond Regular and IBM Plex Sans Regular, renamed Garden Folio and Garden Text. Their SIL Open Font Licenses and original copyright notices accompany the font files in [assets/type](assets/type/). raylib and its embedded dependencies retain their upstream notices.
