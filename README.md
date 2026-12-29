# Gravity Garden

A small, native orbital drawing instrument. Plant masses, give them a velocity, then let gravity draw on an almost-black canvas. Give each body its own ink and reveal its orbit as a print without the moving points. No accounts or online services. Sound is off by default. The free garden opens with **Corolla**, five pastel ellipses whose common focus is a moving, massive star. The trails visible at launch are integrated trajectories, not a background image.

![Corolla, the first study (original Living Canvas rendering)](docs/corolla.png)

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

## Build on Windows (not yet verified)

Use a recent Visual Studio 2022 C++ toolchain with the Desktop development with C++ workload and C++23 standard-library support (including `std::expected`), CMake 3.24+, Git and an OpenGL 3.3 driver. The following is the intended x64 build procedure; neither a native Windows build nor a cross-compile has been run:

```powershell
git clone https://github.com/khdobromir/gravity-garden.git
cd gravity-garden
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64
cmake --build build-win --config Release
ctest --test-dir build-win -C Release --output-on-failure
.\build-win\Release\gravity-garden.exe
```

The embedded raylib build and compiled-in fonts are shared with Linux. There is no Windows installer or claimed tested Windows binary.

## Your first drawing

The game opens in a monitor-sized, resizable window and asks the window manager to maximize it. Press **F11** for borderless mode; press it again to return. Press **Space** to hold time. Drag **from an empty spot in the direction you want the new body to travel**. A longer drag gives it a larger velocity; the arrow shows the direction and speed before you release. A click without a drag plants a stationary mass. Press Space again to watch. Try a sideways launch near the star rather than aiming at its centre. Choose **Star** or **Planet** from the toolbar (or T/P) before planting. A star is a large moving mass, not a fixed point. The dotted path previews the next four simulated seconds of the proposed launch. If the drawing escapes, **F** fits the current system and pauses time; **Original** restores the last named study.

| Gesture | Result |
| --- | --- |
| Left drag empty space | Plant a body and set its launch velocity, with a dotted predictive path. Simulation holds still while dragging. |
| Click a body / I | Open the free garden’s body inspector / cycle bodies, including ones whose heads are hidden. An ordinary drag from a body never changes its velocity. |
| V or Alt + left drag on a body | Explicitly replace its velocity (click without movement sets it to zero). Shift-drag moves it instead. |
| T / P or Star / Planet | Choose the next planting mass: 160 or 1. Both are dynamic bodies. |
| `[` / `]` or M | Adjust selected or planting mass; M cycles 0.08, 1, 12, 160. Esc deselects or cancels an active drag. |
| Right drag / wheel / F | Pan / zoom under the pointer / fit current bodies and pause. If extremely dispersed, fit focuses on the selected body or largest mass. |
| Space / `-` / `+` | Pause or resume / change speed (¼× to 4×); footer controls are clickable too. |
| Delete or Backspace / U | Remove selected body / undo the most recent edit. Physical undo restores and pauses the arrangement; ink undo leaves the orbit running as it was. |
| R | Restore the last committed edit checkpoint and fit; an unedited study returns to its starting composition. |
| Shift + R / Original | Restore the last named study, even after custom editing or clearing. |
| 1–5 / Study > | Load Corolla, Doublet, Figure eight, Saturnalia or Epicycle; next study cycles through them. |
| K or palette button | Cycle Aurora (original pastels), Ember (warm copper), Pelagic (cool ocean), Porcelain (soft pale ink). |
| B or frame button / G | Cycle inertial → mass center → follow if selected; G directly follows the selected body. Select another body and press G to change target. |
| L / exposure button | Switch between fading and long exposure (finite retention, not permanent storage). |
| C / Clear ink | Clear the drawing while keeping all bodies and velocities. |
| N | Start a blank, paused plate; U can restore the previous arrangement. |
| J / Constellations | Open the six authored challenge plates; your free garden is held separately while playing. |
| O / Archive | Save or load a named free garden from local storage. |
| A | In the free garden, view just the lines. A or Esc returns to editing; Space, pan, zoom and PNG export still work. |
| X | Export the current clean drawing as a lossless PNG, even in a challenge. |
| S | Toggle optional event sounds (silent initially). |
| H / Tab / F11 / Q | Field guide / hide or restore the UI / toggle borderless / quit. |

## Atelier: a body as a drawing instrument

Click a moving point, or press **I** to select the first body without catching it. The inspector’s **< / >** arrows and **I** cycle through every body, even one you’ve made invisible. The six swatches follow the active palette. For a fixed pigment, click the hex field, type or paste six RGB digits (for example `A9CFF2`), then press **Enter**. **Esc** cancels. Selecting a swatch again returns to palette-linked color.

**Width** scales that body’s ribbon from 0.5× to 3×. **Brightness** changes the pigment and its soft edge (25–200%); **Opacity** controls coverage (0–100%). **Body** hides the moving point, and **Trail** hides its line. Neither switch stops gravity or sampling. Try hiding the star and leaving its orbit visible; toggle a hidden trail back on and the retained history reappears. The adjacent motion controls change the selected mass or either velocity component; pause with Space for precise adjustments.

Press **A** to see how the whole drawing reads without any moving points, selections or interface. **X** exports exactly that view; **A** or **Esc** returns without changing individual visibility settings. Unlike A, **Tab** hides only the interface and keeps visible bodies in the picture. **U** after a style change restores the prior ink without rewinding time, clearing a line, or dropping a followed body. **R** restores the physical edit checkpoint with its current styling; **Original** intentionally restores the authored colors. The inspector belongs to the free garden; constellation challenges keep their original editing rules.

## Frame and exposure studies

The inertial frame draws where bodies actually travelled in the simulation's stationary coordinates. Mass center draws each sample relative to the center of mass **at the time of that sample**. Follow draws relative to a chosen moving body. Switching frames clears obsolete ink rather than shifting historical curves as if the origin were stationary. Removing the followed body returns to inertial coordinates; editing a frame's origin discontinuously also starts fresh ink. Preset loads restore the inertial frame; the palette and exposure choice remain. Rewind/undo work on body state, not the previous ink or follow target.

Try **Epicycle** (5), select the main orbiting planet, and press G to see the moon relative to it. Try **Saturnalia** (4) with the Pelagic palette and long exposure. Four independent palettes recolor palette-linked geometry (custom hex colors stay fixed); they do not change dynamics or trace history.

## Constellations collection

Press **J** (or the Constellations button) to browse six authored orbital problems. Click a plate, or navigate with Up/Down and Enter; you may attempt any plate. Before launch, drag only the body marked **LAUNCH** to set its starting velocity. All masses, positions and other velocities are fixed. The dotted predictive path helps you tune the launch. Press Space to start/pause; as soon as the plate starts, velocities are locked. R restores that plate's authored initial conditions. F fits and pauses. The usual camera, palette and exposure controls do not affect the objective. Open the collection and choose **Free garden** to restore your suspended sandbox, including its body states, traces and camera.

| Plate | Objective |
| --- | --- |
| First orbit | One full bounded revolution around a star. Learn tangential launches. |
| Double crown | One bounded orbit around a moving binary pair. |
| Resonance | The inner planet finishes two revolutions at roughly twice the outer orbit frequency (ratio 1.90–2.10). |
| Comet passage | Pass through three circles in order in the star's moving reference frame. |
| Syzygy | Two distinct same-ray planetary alignments, separated by a genuine departure from alignment. This is a planar geometric analogue, not a model of real occultation, observer position, radii or inclinations. |
| Rosette | Close a three-lobed relative curve around a moving guide by counterrotating near a 2:1 ratio while remaining within the orbital bands. |

Progress is evaluated after every fixed physics tick, not once per rendered frame. Each plate has a finite simulated-time horizon and explicit geometric constraints; a finished plate demonstrates that specific finite interval, not indefinite astronomical stability. Pausing and thinking consume no simulated time, and retries are unlimited. Completion marks remain during the session; no points, penalty, or locked plates.

## Local archive, drawing export and sound

Open **Archive** (O) in the free garden, type a name, and choose **Save new**. Select a saved name in the list and choose **Load selected** to replace the current free garden. Names are 1–40 ASCII letters, digits, spaces, underscores or hyphens; names are compared case-insensitively and existing files are never overwritten. Leading/trailing spaces and reserved device names are invalid. The local archive lives at:

- Linux: `$XDG_DATA_HOME/gravity-garden` (when the variable names an absolute directory), otherwise `$HOME/.local/share/gravity-garden`.
- Windows: `%LOCALAPPDATA%\gravity-garden` (fallback: `%USERPROFILE%\AppData\Local\gravity-garden`).

New version-2 `.garden` files store individual swatches or custom RGB, stroke settings and both visibility switches for live bodies and the edit checkpoint. Version-1 files still load with their original palette-linked colors, full-opacity default strokes and visible bodies. Both versions store validated floating-point body state, current chronological traces, trail sampling phase, reference frame and follow target, exposure, camera, palette, time controls, planting brush, selection, original study and last-edit checkpoint. A loaded running garden resumes; a paused garden stays paused. Real-time fractional tick remainder, one-step undo history, challenge completion marks and sound preference are session-local and not saved. The archive is for the free garden, so it cannot change the authored constraints of a constellation. Files are limited to 10 MiB. Malformed files are rejected without replacing the live world. Atomic no-clobber publication uses a completed temporary file and filesystem hard link; on a filesystem without hard-link support, saving fails safely rather than overwriting.

Press **X**, or **Export PNG** in the archive, for a clean image of the current view. It reads the actual drawable at its current pixel resolution (including borderless mode), excluding the title, controls, guide, selection rings, challenge gates and prediction overlay. The lossless PNG is written to the `exports` subdirectory of the same local data folder, with a unique timestamped name and no overwrite. Paths are printed to the terminal, and the visible interface reports success or failure. PNG capture supports sides up to 8192 pixels and at most 16,777,216 pixels in total; this bounds the transient framebuffer/encoder memory. Pan and zoom before exporting to compose the picture.

Sound is completely optional. **S** (or the archive's sound switch) enables two quiet, synthesized filtered-noise event cues for actions and completed plates. There is no music, audio-file loading or background soundtrack. If no audio device is available, the game remains silent. Audio initialization is deferred until requested.

## Physical and visual rules

- All bodies exert mutual gravity; ink color and on-screen radius do not affect the force. The solver uses double precision, normalized units (`G=6`) and kick–drift–kick leapfrog at a constant 1/240 simulated second. The pairwise accelerations derive from the same softened potential used by the energy test.
- Bodies are softened point masses (`epsilon=0.65`), not colliding disks: close bodies pass through; no merging, bounce or singular force. This is a drawing instrument, not an astrophysics package.
- Up to 24 masses; mass range 0.05–512, gesture speed limited to 60. A frame consumes at most 0.2 s of real time (192 physics steps at 4×). Long stalls slow simulated time instead of creating an unbounded catch-up loop. Invalid numerical updates are rejected before state is committed.
- Fading ink retains at most 960 samples per body (32 simulated seconds at 30 Hz); long exposure retains at most 5,760 (192 simulated seconds). Switching to long exposure preserves available samples but cannot recover older discarded ink. Switching back retains the newest 960. The maximum stored sample count is 138,240 across 24 bodies, or 2,211,840 payload bytes for pairs of doubles, excluding container overhead. Older long-exposure geometry is drawn at one in four samples, newest 960 at full resolution, with additional subpixel and viewport culling. This caps ribbon segments at roughly 2,160 per body in the long mode.
- Soft-edged ink ribbons are reprojected from stored reference-frame coordinates: zoom and pan do not warp old trails. UI scales with window dimensions, while the actual drawable is rendered directly without a low-resolution render texture. On Linux, X11/XWayland resolution and any further fractional-scale compositor resampling are controlled by the window system.
- Preview copies at most 24 bodies, integrates 960 fixed ticks (four simulated seconds) and returns at most 61 sampled positions in the chosen frame. Recomputed only during a planting or explicit velocity gesture when the velocity changes, at most 15 times/s after the first sample. The live world and accumulated trails are not copied or modified. A chaotic close encounter beyond the preview horizon is not predictable from the displayed line.
- The five studies include physically simulated lead-ins. Doublet has two moving stars; Figure eight starts with a scaled equal-mass choreography under the softened force, not an exact perpetual solution. Saturnalia uses a star and fifteen small positive-mass belt bodies. Epicycle uses a star, orbiting planet and moon, with a small inner companion. These are curated initial conditions, not guarantees of indefinite stability.

## Checks and boundaries

The core tests check six-period orbit closure and relative energy drift, unequal-mass momentum balance, equivalent steps at 30/60 frame partitions, overlapping/near-colliding bodies, invalid input, body/trace caps, historical reference-frame samples and frame removal, exposure capacity transitions, and predicted trajectories against the actual integrator. Six-orbit relative energy drift in the verified test was approximately 3.75e-13. Both new studies were also advanced for a further 60 simulated seconds without numerical failure; this is not a proof of long-term stability. The constellation regression suite integrates each of the six authored solutions (including near-angle perturbations), rejects zero/escape launches and invalid starting edits, tests gate order and alignment hysteresis, and confirms that drawing-frame changes do not change completion ticks.

The desktop client and core tests were built in Release on Debian 13 x86-64. The screenshot above is a real 1280×800 frame drawn by the game with Mesa llvmpipe, **not a mockup or a benchmark**. For an optional offscreen smoke test on Linux, install a system GLFW 3.4 with its Null backend and the OSMesa runtime (Debian: `libglfw3-dev libosmesa6`):

```sh
cmake -S . -B build-offscreen -DUSE_EXTERNAL_GLFW=ON -DGARDEN_NATIVE_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-offscreen --parallel 2
ctest --test-dir build-offscreen --output-on-failure
./build-offscreen/gravity-garden --render-check corolla.png
```

The embedded raylib GLFW backend does not provide this offscreen mode; it is for the regular desktop build. Development checks used scripted inputs in the actual native client with GLFW Null and Mesa llvmpipe:

- Atelier: the opt-in Linux input test drives the desktop entry point. It changes mass, velocity, palette slot, custom RGB, stroke settings and visibility, checks retained trails and compares exported pixels across undo, reload and art-only preview. To retain its actual screenshots, set `GARDEN_NATIVE_ARTIFACTS` to an output directory before running CTest.
- Living canvas/Garden: deliberately launched a massive star out of view, F fit-and-pause, R checkpoint, Shift-R original study, palettes, predictive preview, follow-target deletion, ink clearing, undo, guide, hidden UI and resize to 860×600. F11 switched to 1920×1080 and restored the small drawable.
- Constellations: an incorrect launch failed and retried; all six plates were solved through actual launch drags, forbidden edits were rejected, completion marks appeared, and the free garden's bodies and traces were restored.
- Archive: the core regression tests verify wrapped long-exposure histories, exact subsequent integration, malformed/oversize files, safe paths and no-clobber publication. The app saved, rejected a duplicate, cleared and reloaded the live world with exact traces and display state, reported a selected file disappearing, and refused archive access within a challenge.
- Export: actual 1280×800 and 1920×1080 lossless PNGs were pixel-identical to the clean HUD-hidden rendering of the same view. A blocked export destination reported an error without damaging the existing image. The test harness rebinds the OSMesa context after resizing so its software pixel buffer follows the new drawable.
- Audio: the default startup made no audio initialization attempt. Explicit enabling without an audio device failed safely; the game remained usable and silent.

A real interactive X11/Wayland session, physical mouse, fractional compositor scaling, physical audio playback, Windows and performance on the owner's laptop were **not** verified in this environment. Linux x86-64 development packages are standalone archives, not universal installers. See [DESIGN.md](DESIGN.md) for scope.

## Typeface notes

The title and controls use ASCII subsets of Cormorant Garamond Regular and IBM Plex Sans Regular, renamed Garden Folio and Garden Text. Their SIL Open Font Licenses and original copyright notices accompany the font files in [assets/type](assets/type/). raylib and its embedded dependencies retain their upstream notices.
