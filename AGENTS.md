# Repository instructions

## Unit and ability tradeoffs

When proposing or reviewing a unit, ability, or mode, define the decision it gives the player. For each choice, state its concrete benefit, what the player gives up or risks, and a plausible game situation in which it is the better pick. Name the observable behavior that delivers the benefit. Access restrictions, labels, or small stat differences are insufficient unless they change a decision the player actually faces.

Compare choices in the same scenario. Describe who controls the action, what resources or unit commitments change, and what happens when conditions go wrong. If one choice is routinely better or another mainly removes options, revise the design before treating it as ready. Use the charter and source research to explain why the tradeoff fits the unit’s role.

## Game model references and revision notes

When you create or revise a game model, archive the references and review artifacts as part of the same change.

- Use the model's category under `ReferenceArchive/Riverfront/<model>/`. Create a category for a new model and reuse the existing category for revisions. Preserve the original images, screenshots, sketches, guides, and other reference files supplied for the work. Record external sources such as YouTube with their URLs and relevant timestamps. Save useful review screenshots or previews produced during the work in the same category.
- Update `ReferenceArchive/Riverfront/manifest.csv` for each archived media file with its category, section, relative path, original source, byte size, and SHA-256 checksum. Link the model's gallery or source notes from [the model reference index](docs/riverfront-model-references.md). Use workspace paths for archived files so the records still work after temporary attachments or build outputs disappear.
- Add or update a brief Markdown note under `docs/model-notes/` and link it from the index. Record what changed and why, which references informed key choices, where the model and its source or import tools live, and what was reviewed. Include any relevant limitations, intentional simplifications, or follow-up ideas. Credit sources when known and identify any reference material used directly in the asset.
- Keep the index and revision notes in Git. Keep media in the existing ignored local archive and include the gallery and note links in the handoff.

## Unit voice preservation

All unit voice settings — stored Gemini `voice_id`s, Qwen3-TTS speaker/prompt profiles, and radio/handset DSP parameters — are locked in [Tools/RiverfrontAudio/voice_profiles.json](Tools/RiverfrontAudio/voice_profiles.json).

- Whenever adding or revising dialogue for an existing unit, load and reuse that unit's exact locked voice settings unchanged so additions sound like the same person.
- Never call `voices.create()` for an existing unit or silently fall back to a different built-in voice if a locked voice fails to resolve; fail loudly and resolve the issue instead.
- If a brand-new voiced character or unit is created, record its final `voice_id`, prompt/speaker settings, and DSP configuration in `Tools/RiverfrontAudio/voice_profiles.json` as part of the same change.
