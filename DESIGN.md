# Gravity Garden

A quiet 2D celestial sandbox in which gravity is the brush. The player arranges initial conditions, releases time, and watches beautiful orbital drawings grow in the dark. Scientific clarity meets generative printmaking. The project is intentionally small, lightweight and maintainable.

## Experience

The first moment should be a living painting, not an empty editor: a restrained star and a few luminous orbits in motion against a near-black field. No starfield clutter, fake nebulae, compulsory tutorial, gratuitous gradients or huge blooming blobs. Think precise mathematical engravings in colored light, subtle atmosphere, a little negative space, and an unhurried rhythm. Fine pastel trails (mint, ice blue, lavender, amber, rose), a crisp bright head on each moving body, quiet labels that never compete with the image. Orbit crossings remain legible. The interface should feel deliberately typeset and compact. One action hides it completely.

The satisfying loop is: pause, plant a body, drag an initial velocity vector, release, observe, adjust, reset and start another drawing. No penalties for experimentation. A short predictive path in a later milestone can make experimenting more intentional. A stationary star is not mandatory: massive bodies can mutually attract. Camera movement should not warp old trails, and a rewind/reset clears obsolete drawing history.

## Milestones

1. **Living canvas:** a complete playable single-screen 2D desktop prototype, gravity, editable initial bodies and velocity, time control, zoom/pan, fine glowing trails, restart and a small set of demonstrable initial conditions. Visual and physical clarity before content. No account, level system, sound or file-format infrastructure in this milestone.
2. **Garden:** improved lightweight UI, palettes, presets, alternate reference frames and predictive orbit preview; measured bounded trace retention and deliberate long-exposure behavior.
3. **Constellations:** a handful of authored puzzles (sustained orbits, period ratios, comet waypoints, periodic occlusions, geometric patterns). Check reproducible physical outcomes rather than subjective beauty.
4. **Finishing:** saved gardens, picture export, optional unobtrusive sound, documented Linux/Windows builds.
5. **Atelier, first tools (5.1):** each body can be both a gravity source and an independent drawing instrument. Its pigment, line weight, light, opacity and visibility change the picture, not the simulation. The same compact inspector pairs these choices with mass and velocity. One key leaves only the engraved trajectories. Next is lithography; timeline editing is outside this stage.
6. **Atelier, gravitational lithography (5.2):** active orbital ink can be frozen into up to four independently visible and ordered plates. Geometry and pigment are fixed in the drawing frame; camera changes project every plate without altering the recorded path. A deliberate frame switch starts fresh active ink and offers to freeze the former view first. Local archives preserve the complete composition.
7. **Atelier, orbital choreography (5.3):** a separate, editable score defines an initial world and a bounded sequence of fixed-tick events. Creation, mass changes, impulses and deletion address stable body IDs, with stable order at equal ticks. Seeking and restarting re-integrate the same initial conditions.
8. **Atelier, engraving scores (5.4):** the same timeline starts/stops ink, freezes visible paths, changes reference, style and palette. Motion keeps running while the pen is held; replaying the score regenerates, rather than duplicates, its layers.
9. **Atelier, finished prints (5.5):** archive v4 preserves the complete score and reconstructs its playhead, retaining old archives. Custom-size PNG redraws geometry rather than stretching an image. Three editable integrated demonstration scores teach practical compositions.

## Milestone 1 requirements

- Native C++ desktop application with raylib and simple shaders if needed; modern C++ features only where they improve clarity, correctness or measured efficiency. Avoid depending on incomplete compiler features. Keep the physics core independent from rendering for executable tests.
- Newtonian N-body motion in normalized units, double precision, a fixed physics step and a symplectic integrator (kick-drift-kick leapfrog or equivalent). Frame rate does not set simulated time. Bounded accumulation and finite-state checks. Handle close approaches robustly (document softening/collision handling), with useful two-body and unequal-mass behavior. No astronomical accuracy claims or arbitrary hidden forces.
- Multiple bodies, reasonable mass and initial velocity controls. Pause/resume, slow/fast simulation, reset, clear, remove/select as appropriate. Mouse controls and concise help. Zoom/pan keeps drawing and body positions aligned. Use a sensible curated initial preset at launch; allow starting a blank canvas. Make selecting/editing an intentional gesture distinct from moving the camera.
- Stable and visibly smooth trajectory lines, bounded memory and drawing workload, subtle glow without washing out thin lines, deterministic default colors. Ensure trails do not incorrectly connect discontinuous states. Controls remain legible on a 1080p laptop; clear UI focus. No mandatory external assets or online service.
- Build from a clean checkout, pin external dependency revisions, document exact commands and input. Unit tests for deterministic fixed-step behavior, two-body orbit/energy drift, pair symmetry, close approaches and bounds, plus a real executable run and visual inspection if the environment supports it. Keep tests focused and quick. Record actual verification and unverified laptop/GPU results separately. Avoid speculative architecture, huge seed sweeps and scope creep.
- Acceptance: an observer can immediately enjoy watching the scene; a new player can create and launch a body, alter time, reset, clear, and navigate without understanding code. The scene remains responsive; no obvious numerical explosion, visual trails or UI defects. Stop after a polished first playable stage and request owner feedback.

The maintainer owns design and release decisions. Prefer the smallest complete change, readable documentation, verified claims, and conventional commits. Long Exposure is a separate project and must remain untouched.
