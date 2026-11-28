# M224 light mortar section

This note collects the M224 prototype facts, research sources, and review artifacts. The [original requirements record](m224-original-requirements.md) preserves the initial functional brief. The [support redesign](m224-support-redesign.md) records the later mode changes.

## Prototype summary

**MORTAR 1** is a separate Allied support unit with two mortar teams. The deployed prop is original game art with a raised tube, olive base, and two visible support legs. Each station has three crew members in the existing US infantry art style. The equipment photo informed the exterior silhouette and color. See the [visual reference gallery](../../ReferenceArchive/Riverfront/M224-light-mortar/visual-references.md).

| Mode | Current prototype behavior |
| --- | --- |
| **General Support** | Both teams remain together and can support any eligible friendly infantry squad. |
| **Direct Support** | Both teams remain at their selected position and support the assigned infantry squad. |
| **Attached** | One team follows the assigned squad and sets up after moving; the other remains visible at the split point. Returning to a two-team mode orders the detached team to regroup. |

Select an infantry squad and **Shift + right-click** an enemy marker or ground point to request fire through that squad. With MORTAR 1 selected, right-click an enemy marker or **Shift + right-click** the ground to use an eligible spotter. The game marks the target area and queues one launch per available team. Orders need an eligible observer and are held if a friendly unit is near the marker. Press **X** with MORTAR 1 selected to stop and cancel queued launches. Rounds already in flight still land.

This prototype has one impact round type and a visible deployed prop. The section shares the smoke-and-dust impact effect with the grenade launchers. Fire-control distance, setup time, delay, and stock are game balance settings. Other ammunition types and distinct mobile equipment are open follow-up work.

## Fire-mission radio implementation

The prototype has synthetic voices for Alpha, Bravo, Charlie, and Mortar One. It uses authored variations for requests, acknowledgements, corrections, and closeouts, with captions synchronized to playback. The handset processing includes radio-band filtering, compression, receiver hiss, push-to-talk clicks, and squelch endings. Nearby squad voices use the field mix.

The first voice bank used Piper. The replacement bank used **Qwen3-TTS-12Hz-1.7B-CustomVoice** locally, with Python 3.11, CUDA PyTorch 2.7.1, SciPy, and `qwen-tts` 0.1.1. The packaged game plays baked audio. The [voice generator](../../Tools/create_riverfront_mortar_radio.py), [sound generator](../../Tools/create_riverfront_mortar_sounds.py), [Unreal import script](../../Tools/import_riverfront_mortar_radio.py), and [voice notices](../../Content/ThirdPartyNotices/Riverfront-Mortar-Radio.txt) contain implementation and credit details.

## Voice and audio reference index

All user-provided YouTube references and their time ranges are listed here. The dialogue observations below came from YouTube's auto-generated captions. They describe wording and turn order only; they do **not** establish vocal tone, performance, mix, or other qualities that require listening to the audio.

### Human-voice references

| Source | Relevant time | User's intended use | Caption-based observations |
| --- | --- | --- | --- |
| [*Call for Fire – 81mm Mortars*](https://www.youtube.com/watch?v=1uUgGFc2FZ8) | **0:01–2:36, voice portions only.** Skip the launch sound at the end for this voice review. | Fire-mission radio language, readbacks, corrections, and range-side speech. | At 0:01 the observer calls “Adjust Fire, polar”; direction and distance follow at 0:10, with a readback at 0:20. The clip continues through target details, message to observer, shot/splash calls, and corrections. Informal remarks appear between radio calls. |
| [*Generation Kill* fire-mission excerpt](https://www.youtube.com/watch?v=K9uXLzZyucI) | **2:10–2:53** | Radio chatter and nearby squad chatter in the same scene; use for style, timing, and sound-mix comparison. | The selected excerpt begins with a grid-designator reconfirmation around 2:11. A corrected readback and message to observer follow around 2:17–2:31, then the splash countdown and nearby reactions. |

**Audio supplied for review:** The user-provided [81mm source MP3](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-sources/call-for-fire-81mm-mortars.mp3) is archived with its full 164.37-second duration. A [0–156-second review cut](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/call-for-fire-81mm-voice-review-0-156s.wav) excludes the closing mortar-fire effects, as requested for this voice task. Technical inspection confirms a 44.1 kHz stereo MP3; the review cut is mono, 44.1 kHz. These measurements and the captions establish file structure and dialogue timing only. They do not establish what the voices sound like.

**Listening status:** The actual human voices have not been perceptually auditioned in this session. The media was decoded and prepared, but no accessible audio-perception tool was available here. Do not attribute voice-performance conclusions to these references until someone directly listens and records them.

### Sound-effect source recordings

| Source | Use |
| --- | --- |
| [V1/3 Mortar Range B-Roll](https://www.dvidshub.net/video/830405/v1-3-mortar-range-b-roll), Hassanen Attabi | Three distinct launch recordings for the mortar's attack and decay. |
| [Explosion B-Roll](https://www.dvidshub.net/video/462158/explosion-b-roll), Paul Criner | Downrange impact recordings used as source material for the designed game effect. |

These source recordings inform the completed mortar effects. They are separate from the human-voice comparison above.

## New radio voice golden sources and iteration 03

Three user-supplied MP3 recordings were archived intact in `ReferenceArchive/Riverfront/M224-light-mortar/audio-sources/`: Afghanistan CAS ambience, Generation Kill radio chatter, and the ODA-951 Call for Fire highlight. Six timestamped WAV excerpts and locally generated draft transcripts are in the [radio golden-source excerpt set](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-reference-excerpts/README.md). Draft transcript wording is explicitly uncertain and is not validated script; preserve the audio for human listening to delivery, turn-taking, radio texture, squelch, and nearby speech. No source audio was sampled into the candidate speech or static bed.

[VoiceDesign iteration 03](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-03-dry-voice/README.md) compares the previous Qwen VoiceDesign baseline with three prompt-only dry delivery changes using the same line and handset DSP. The local proxy ranked the baseline highest (69.6/100; the three new directions scored 61.4–66.0), so this pass did not establish an improvement. These proxy values do not judge acting or natural reverb. The user approved the baseline and close-dry directions as quite good and clipped-urgent as very good; measured-authoritative was rejected and its audio was removed. The [selected voice checkpoint 01](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-checkpoints/qwen-voicedesign-selected-01/README.md) records prompts, model, DSP parameters, seeds where available, and the reproducibility gap for the baseline seed. The next audition uses a corrected script ending clearly in “Over,” slower prompts and 0.93 pitch-preserving tempo, plus isolated exploratory TX/RX cue tests and source openings. See [audition 04](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-04-slower-beeps/README.md). After review, the initial synthetic TX/RX test tones were rejected and removed. A later signal inspection of the Generation Kill excerpt located ~1 kHz bursts before speech turns. The user liked the extracted between-turn bed and found the beep better, but correctly noted the radio chain had not been restored. The user explicitly identified audition 03 baseline, close-dry, and clipped-urgent radio renders as the sound target. Audition 04 now has `target03` renders using those documented settings (332–2,600 Hz, 6:1, +6 dB, 1.4 drive, -45 dBFS static), while retaining the Generation Kill bed at the liked -45 dBFS level. The previous audition 04 renders used stronger audition 02 voice processing and are superseded. The latest set offers no added beep and three source-beep gain options (-44/-40/-36 dBFS). The bed may contain scene noise as well as receiver hiss; direct listening review remains necessary.

## Review artifacts and implementation references

- [Mortar prop](../../Content/Riverfront/Infantry/SM_LightMortar.uasset) · [Mesh generator](../../Tools/create_riverfront_mortar_prop.py) · [Unreal import script](../../Tools/import_riverfront_mortar_prop.py) · [Section gameplay code](../../Source/ModernCombatRTS/RiverfrontMortar.cpp)
- [Archived radio preview](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/riverfront-mortar-radio-preview.wav)
- [First directed artillery request sample](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/riverfront-artillery-request-sample-01.wav) · generated from the fixed short script in the plan with local Qwen3-TTS-12Hz-1.7B-CustomVoice and the existing handset DSP. It contains two radio roles, four turns, and no weapon or impact sounds. This is a candidate for user review, not an approved replacement voice bank.
- [Voice approach audition 01](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-01/README.md) · matched samples of the current Qwen Ryan preset, Qwen VoiceDesign, Kokoro `am_michael`, and Chatterbox Base. The exact same fire-mission line and handset processing were used for each. The dry and processed takes are archived together; no voice was approved from this audition yet.
- [Voice audition 02, locally scored and DSP-tuned](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-02-local-tuned/README.md) · all four dry candidates were run through the same `radio_fx.py` settings and local CLAP/acoustic evaluator. Qwen VoiceDesign ranked highest by the heuristic (81.9/100); a four-pass auto-tune kept pass 2 after the next pass regressed. This is a listening candidate, not a user-approved production voice.
- [Radio FX evaluation trial 01](m224-radio-fx-eval-trial-01.md) · earlier acoustic-only comparison of three handset DSP variants. The current local CLAP/performance proxy and bounded auto-tuner are documented in audition 02 and `radio_fx.py`.
- [Observer voice only, sample 02](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/riverfront-artillery-observer-voice-only-02.wav) · after the user preferred the third transmission in sample 01, this track uses only the Ryan voice preset for the observer's request, coordinates, and correction. It keeps the same Alpha handset DSP and excludes the other role and weapon audio.
- [Saved Qwen voice preset and generation settings](../../Tools/riverfront_mortar_voice_presets.json) · records the model/runtime version, exact speaker direction, lines, seeds, handset parameters, sample checksum, and user feedback. Treat it as a comparison baseline; the user rated the follow-up “okay but not great” and wants to try a different voice approach next.
- [radio_fx.py trial 01 output](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-fx-trial-01/radio_out.wav), [dry input](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-fx-trial-01/dry_voice.wav), [measured profile](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-fx-trial-01/radio_profile.json), and [extracted quiet-channel sample](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-fx-trial-01/reference_noise.wav). This run used the archived 81mm MP3, the three-line observer script, and the saved Ryan preset through a local Qwen TTS backend. The profile measured 164.374 s at 44.1 kHz, RMS -19.80 dBFS, P90–P10 frame range 20.82 dB, effective speech energy 80–2068 Hz, recommended radio band 220–2600 Hz, median pause 0.21 s, and a syllable-nucleus proxy of 4.76/s. The extracted 3.02 s quiet span had a 251.7 Hz spectral centroid and near-zero spectral flatness; review its noise texture before treating it as representative radio static.
- [Before-and-after handset comparison](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-before-after.wav)
- [Packaged mortar game mix](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/mortar-mission-mix.wav)
- [Mortar effects comparison](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/mortar-effects-comparison.wav)

## Audition 03 recreation check

The [separate audition 03 recreation folder](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-03-recreation-01/README.md) regenerates baseline, close-dry, and clipped-urgent voices using the recovered Qwen seeds and pinned model snapshot. All dry renders are byte-identical to their originals. The recreated radio renders correlate 0.9981–0.9982 with the approved WAVs and were evaluated against those originals using the local CLAP/acoustic/prosody judge. The reference WAVs were not overwritten.

Reproduce the mode review with `-RiverfrontMortarProof` and `-RiverfrontCaptureDir=<absolute-path>`. Reproduce the radio mix capture with `-RiverfrontMortarRadioProof -RiverfrontRecordMix -RiverfrontCaptureDir=<absolute-path>` and sound enabled. For hidden or offscreen Windows capture, set `-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0` so the master output stays audible.
