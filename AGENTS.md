# Repository instructions

## Unit and ability tradeoffs

- When proposing or reviewing a unit, ability, or mode, name the player decision: its observable benefit, what is given up or risked, and a concrete scenario where it beats alternatives.
- Compare options in the same scenario. If one choice is routinely dominant or mainly removes options, revise it before calling it ready.

## Game model references and revision notes

- Keep binary reference and review media in the ignored local `ReferenceArchive/Riverfront/<model>/` folder; never commit large media to Git.
- Write a brief note under `docs/model-notes/` for finalized model additions or major revisions. Update `ReferenceArchive/Riverfront/manifest.csv` and [the model reference index](docs/riverfront-model-references.md) when archiving new external references or closing a model milestone (not on intermediate look-dev iterations).

## Unit voice preservation

- All unit voice settings (Gemini `voice_id`s, Qwen3-TTS profiles, radio/handset DSP parameters) are locked in [Tools/RiverfrontAudio/voice_profiles.json](Tools/RiverfrontAudio/voice_profiles.json).
- Reuse an existing unit's exact locked settings unchanged. Never call `voices.create()` for an existing unit or silently fall back to another voice—fail loudly instead.
- Record any newly created voiced character or unit in `Tools/RiverfrontAudio/voice_profiles.json` in the same change.
- For tactical military radio dialogue (Call-for-Fire, grid coordinates, azimuths, target IDs), use a measured tempo with a slight comma-like pause after every individual spoken digit and a distinct beat pause just before keying out `over` or `out`.

## Shared project entry points

- [Source/ModernCombatRTS/RiverfrontUnitSpec.h](Source/ModernCombatRTS/RiverfrontUnitSpec.h): single baseline stats table (HP, damage, range, interval, yaw, supplies, vehicle/air flags) for all unit types.
- [Source/ModernCombatRTS/RiverfrontSystemsTest.cpp](Source/ModernCombatRTS/RiverfrontSystemsTest.cpp): fast headless `ModernCombatRTS.Riverfront.*` automation tests for unit specs, combat geometry, balance invariants, and shipments.
- [Tools/riverfront_ue_import.py](Tools/riverfront_ue_import.py): shared Unreal Python commandlet helper for GLB static-mesh and WAV `SoundWave` imports.
- [Tools/riverfront_media.py](Tools/riverfront_media.py): shared FFmpeg resolver, exact-parity A/V mixing/encoding (no `-shortest`), and `contact-sheet` / `ab-sheet` CLI.

## Workspace skills

Load workspace skills automatically by task type (skip for pure questions or docs-only chats):

- `nano-coding` ([SKILL.md](.agents/skills/nano-coding/SKILL.md)): load before editing or refactoring `Source/` C++ or `Tools/` Python (lean code structure, tight blast-radius edits, reuse before abstraction, exact trust boundaries).
- `rts-gaming-skill` ([SKILL.md](.agents/skills/rts-gaming-skill/SKILL.md)): load before 3D model, Blender, VFX, audio/video, or visual proof-capture work (load `references/blender-3d-pipeline.md` only for Blender modeling/rigging/export).
