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

## Workspace skills

User-invoked skills under `.agents/skills/` (loaded on request, not always-on):

- `nano-coding` ([SKILL.md](.agents/skills/nano-coding/SKILL.md)): lean code structure, tight blast-radius edits, reuse before abstraction, and exact trust boundaries.
- `rts-gaming-skill` ([SKILL.md](.agents/skills/rts-gaming-skill/SKILL.md)): deterministic proof captures, contact-sheet look-dev, Blender `--python-exit-code 1` hygiene, exact A/V parity, and one-call QA.
