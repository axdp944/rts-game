---
name: rts-gaming-skill
description: >-
  Visual look-dev, asset, audio, and video workflow for ModernCombatRTS on Windows (UE5 C++,
  Blender bpy, and Python/FFmpeg) — load automatically before 3D modeling, rigging, Blender renders,
  VFX, audio/video assembly, or visual proof captures. Covers deterministic proof captures, low-turn
  contact-sheet review, Blender headless hygiene, vectorized audio/video parity, and one-call QA.
---

# RTS Gaming Skill

Keep visual, asset, audio, and video iteration fast, deterministic, and low-turn on Windows (UE5, Blender `bpy`, Python/FFmpeg).

## 1. Fast Inner Loops & Deterministic Specs

- **Check cheap stages first**: Validate silhouettes, proportions, pivots, and materials in Blender before paying for UE Python import, C++ build, cook, and package cycles.
- **Fix deterministic specs up front**: Declare resolution, FPS, frame count/duration, RNG seed, camera rig, and unit spawn/order beats as explicit constants before capturing or rendering so every run is repeatable.
- **Table-driven beats and rigs**: Store multi-angle cameras, prop placements, shot/capture beats, and audio cue tables as compact literal tables instead of duplicating scripts per angle or sequence.

## 2. Contact-Sheet Look-Dev (Low-Turn Visual QA)

- **One sheet instead of solo frames**: Never inspect 10+ individual screenshots across separate turns. Capture 6–8 representative views or keyframes—e.g. Blender front/side/3-4/top-down/close-up, or UE5 elevated tactical + close-up `F`-camera + action beats from `-RiverfrontFrames`, `-RiverfrontCombatProof`, or `-RiverfrontSquadProof`—and tile them into **one** contact sheet (`3x2` or `4x2`, ~1440 px wide using Pillow or the project's bundled `ffmpeg`). Inspect the sheet in a single image-view turn, fix defects, and verify with one updated sheet.
- **Before/after A/B sheets**: When revising a model, shader, terrain pass, lighting, or VFX, render matched camera angles/timestamps side-by-side against the baseline so regressions jump out immediately.
- **Targeted crops only**: Pull a 1:1 crop only to verify text/HUD legibility or inspect a specific defect spotted on the sheet.

## 3. Blender & Pipeline Hygiene

- **Fail loudly in headless Blender**: Always pass `--python-exit-code 1` to headless Blender runs so Python exceptions fail immediately instead of exiting `0`.
- **Blender 3D pipeline reference**: For hard-surface `parts.json`/zero-gap checks, character mesh cleanup, part-tagged rigging/rule-based weights, animation QA, and safe FBX/GLB export, read [references/blender-3d-pipeline.md](references/blender-3d-pipeline.md).
- **Fix at the source**: Route visual and asset defects back to the originating Blender/Python generator, material, or UE source code rather than patching downstream captures or outputs.
- **Keep reusable tools clean**: Reusable CLI flags (`argparse`, `--cap-dir`, `--compare`) in `Tools/` are expected and fine to keep. Remove unused imports, dead code, and temporary frame dumps before finishing, and never vendor third-party libraries.

## 4. Vectorized Audio & Exact A/V Parity Floor

- **Bounds-checked vectorized mixing**: Synthesize and mix audio in vectorized NumPy/SciPy buffers. Clamp every write cleanly within `[0, N_SAMPLES)` and trim decay/reverb tails to `N_SAMPLES`.
- **Exact stream parity**: Match `N_FRAMES = round(DUR * FPS)` and `N_SAMPLES = round(DUR * SR)` exactly without muxer stream-truncation flags hiding length drift.
- **Loud pre-mux assertions**: Before encoding, assert that audio is finite (`NaN`/`Inf`-free), non-silent (`peak > 1e-3`), has exact length `N_SAMPLES`, and is peak-normalized without clipping.
- **Locked unit voices**: Reuse exact locked settings from `Tools/RiverfrontAudio/voice_profiles.json` for existing units (see `AGENTS.md`).
- **Tactical radio dialogue pacing**: Military radio transmissions (Call-for-Fire, grid coordinates, bearings/azimuths, and mortar target numbers) use a measured, unhurried tempo—never rushed. Format every individual spoken digit in coordinates, azimuths, and target IDs with a slight pause after each number (comma-separated digits, e.g. `Grid, one, eight, four. Five, two, nine.` / `target Alpha Bravo, one, zero, zero, one.`), and leave a distinct pause beat just before keying out `over` or `out`.

## 5. One-Call Verification & Lock Checks

Run a single combined check pass before accepting a capture, render, or video:

- **Visual lock**: Confirm non-black frames, expected resolution, FPS, and frame count, and generate one final tiled QA sheet covering the key angles/beats.
- **Audio lock (when audio is present)**: Confirm matching A/V duration, non-silent peak/RMS, and no `NaN` or clipping.
- **Gameplay & performance (UE5 changes)**: Run relevant Unreal automation tests (`ModernCombatRTS.Riverfront.EngagementRules`, `ModernCombatRTS.Riverfront.ShipmentCreditsOnce`) and check frame-time CSV regressions when touching shaders, VFX, polycounts, or tick logic.
- **Scope honesty**: Scripted proofs verify visuals, motion, audio sync, and rules—explicitly note when interactive feel, controls, or balance still need human playtesting.

---

Adapted from `NVlabs/nanolize` (`nano-code2video/skill/` and review concepts from `nano-code2video/harness/`), Apache License 2.0 — see [APACHE-2.0.txt](../APACHE-2.0.txt).
Modifications: distilled for Windows UE5 + Blender + Python game development; omitted Linux/bash recipes, token-golf idioms, anti-CLI/anti-helper bans, and unused web/GLSL stacks (`threejs`, `moderngl`, `capture.cjs`, C++ stdout RGB piping).
