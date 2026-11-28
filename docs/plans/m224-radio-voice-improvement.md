# M224 radio voice improvement TODO

## Goal

Improve the mortar fire-mission radio and nearby squad chatter so the performances feel distinct, human, varied, and grounded in the user's audio and video references. Preserve the existing mortar effects work. Do not produce or replace a full voice bank until the user approves a short sample.

## Execution checklist

### 1. Revisit the supplied references

- [x] Retrieve auto-generated captions and map the spoken sequence and timing in both clips. Those structural observations are recorded in the [M224 audio research notes](../model-notes/m224-light-mortar.md#dialogue-structure-identified-from-captions).
- [ ] Listen to the human voice portions listed in the [voice and audio reference index](../model-notes/m224-light-mortar.md#voice-and-audio-reference-index). Skip the launch sound. Focus on radio delivery, cadence, voice character, pauses, and radio treatment.
- [ ] Record specific audible targets from both clips before choosing a production approach. Separate performance targets (voice, delivery, pauses) from post-processing targets (bandwidth, hiss, compression, squelch). Captions do not complete this item; verify voice qualities by listening to the excerpts.
- [ ] Use the supplied references for style, timing, and sound design. Do not treat reference dialogue or performances as source recordings for the game's lines.

The caption pass is complete. The user has since supplied the 81mm reference as an MP3; it is preserved with a voice-review cut that excludes the closing mortar sound. The file was technically decoded, but direct listening is still open because this session has no audio-perception path. No vocal-tone claims are inferred from captions or waveform measurements.

### 2. Define one small comparison

- [x] Select a compact exchange with an observer's request, section acknowledgement, correction after impact, and nearby squad reaction. Target 20–25 seconds so the dialogue can stay clear without forcing an unnatural speaking rate.
- [x] Fix one script, three roles, timing beats, and a test delivery arc below. Keep these constant across candidates so the comparison measures performance rather than script changes.
- [x] Set review criteria: audible role distinction, natural turn-taking, clear radio phrasing and correction, a convincing radio versus field-voice contrast, and urgency that stays controlled.

## First comparison script

This is a short voice-performance excerpt, not a complete Call for Fire or Message to Observer. The full mission dialogue must retain the user's researched three-transmission procedure, readbacks, MTO, and observer corrections. No weapon or impact effects are included in this dry voice comparison; the impact is only a timing cue.

| Approx. time | Speaker | Fixed line | Test delivery |
| --- | --- | --- | --- |
| 0:00–0:03 | Viper One, observer | “Steel Rain, this is Viper One. Adjust fire, grid. Over.” | Controlled, compact request. |
| 0:03–0:05 | Steel Rain, mortar section | “Viper One, this is Steel Rain. Send grid. Over.” | Measured, distinct reply. |
| 0:05–0:08 | Viper One | “Grid four-eight-two-nine-one-five. Enemy squad in the open. HE, one round. Over.” | Clear coordinates, then brief target description. |
| 0:08–0:10 | Steel Rain | “Grid confirmed. One round, HE. Shot, out.” | Precise readback, no theatrical emphasis. |
| 0:10–0:11 | Timing cue | `[Impact; silence in the dry voice comparison]` | Leave a short beat before reactions. |
| 0:11–0:13 | Nearby rifleman | “Heads down! That was close.” | Immediate, local, conversational; no radio filter. |
| 0:13–0:17 | Viper One | “Short and left. Right fifty, add one hundred. Over.” | Quick correction, steady under pressure. |
| 0:17–0:20 | Steel Rain | “Right fifty, add one hundred. Out.” | Clean repeatback; clipped close. |

For the initial comparison, give all three roles clearly different identities and delivery while keeping each role consistent across candidate takes. Keep the radio voices dry for this first audition; add handset processing only after the underlying performances are judged. The target arc is calm procedure, a brief increase in urgency around the impact, then a concise correction. These are test directions, not claims about the exact vocal qualities in the references, which still need direct listening.

Review the sample against five questions: Can the three speakers be distinguished without captions? Do the turns sound like people communicating rather than reading a script? Are the coordinates and correction intelligible on first listen? Does the nearby line sound physically present while the radio voices sound remote even before filtering? Does urgency rise briefly without turning into movie-trailer shouting?

### 3. Generate a low-cost sample set

- [x] Compare a small number of candidate approaches using only this exchange: the existing Qwen Ryan preset, Qwen VoiceDesign, Kokoro `am_michael`, and Chatterbox Base. A short matched audition exists; see [audition 01](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-01/README.md). This pass focused on the local alternatives; the OpenAI/Gemini paths remain possible later comparisons if separately configured.
- [ ] Give each role distinct delivery direction. Keep the observer, mortar operator, and nearby squadmate audibly different in pitch, pace, composure, and urgency.
- [x] Export the first candidates dry, with no radio filter, so the underlying voice and acting can be judged clearly.
- [x] Limit the first pass to a few candidates. No line bank was generated.

**Immediate audition sample:** At the user's request, one 28-second radio-treated request/readback sample was generated before the planned dry A/B set. It uses local Qwen3-TTS-12Hz-1.7B-CustomVoice, the existing handset DSP, and two directed roles (Ryan for the observer; Uncle_Fu for the mortar section). The four turns are: “Steel Rain, this is Viper One. Adjust fire, polar”; “Viper One, this is Steel Rain. Send direction and distance”; “Direction one-six-zero-zero, distance eight hundred. Enemy squad in the open”; and a coordinate readback from Steel Rain. The file is [archived here](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/riverfront-artillery-request-sample-01.wav). This is a quick candidate for user feedback, not the controlled dry comparison; dry candidates and reference listening remain open.

After the user identified the third transmission in sample 01 as the preferred voice, a second 19-second track was generated using only that Ryan preset and one consistent observer direction. It contains the request, coordinates/target description, and a correction, all through the same Alpha handset DSP. [Sample 02](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/riverfront-artillery-observer-voice-only-02.wav) is the focused voice candidate for the next review.

The complete [Qwen preset and sample settings](../../Tools/riverfront_mortar_voice_presets.json) are now saved with the sample checksum. User rating: “OK but not great.” Keep this version as a comparison baseline and use a different voice approach for the next audition.

The local CLAP evaluator was then implemented and used to score all four existing processed auditions. Qwen VoiceDesign ranked highest on that initial pass. For a matched DSP comparison, all four dry voices were reprocessed with the same `radio_fx.py` settings; the VoiceDesign candidate scored 81.9/100. A four-pass auto-tune run scored 81.7, 81.9, and 80.5 over its completed passes, selected pass 2, and stopped on regression. See the [audition 02 gallery and reports](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-02-local-tuned/README.md). These heuristic scores are only ranking aids; the selected short WAV is still awaiting the user's listening review. No API key or subscription authentication was used.

### 4. User review gate

- [x] Deliver the candidate samples side by side with a short note identifying the model, voice, and direction used for each. Include the exact script and the reference-based criteria. The matched samples and reports are linked from audition 02.
- [ ] Ask the user which candidate is closest and what specifically still sounds wrong.
- [ ] If all candidates miss the target, stop generation. Use the feedback to change the approach, then make another small sample. Do not scale a rejected approach.
- [ ] Proceed only after the user approves the underlying voice performance and character distinction.

### 5. Validate radio treatment in context

- [ ] Apply the existing handset processing to the approved dry performance: radio bandwidth, compression, noise, push-to-talk opening, and squelch close.
- [ ] Mix a short excerpt with the existing mortar launch and impact audio plus nearby field chatter. Keep launch/impact asset work separate from dialogue tuning.
- [ ] Deliver the processed sample for a second user review. Check voice intelligibility, radio/field contrast, pacing between transmissions, and that the radio effect does not hide the performance.
- [ ] Revise only the specific issue identified in the review and return another short excerpt if needed.

### 6. Build and integrate the approved bank

- [ ] Once both dry voice and processed mix are approved, select a production method and record its exact model/version, settings, prompts, voice IDs, and generation dependencies.
- [ ] Generate the full set of authored call-for-fire lines and event variants. Keep role voices consistent while varying delivery and line takes where appropriate.
- [ ] Import the approved clips into Unreal, connect them to the existing fire-mission event flow, and retain captions synchronized to the spoken lines.
- [ ] Capture a packaged-game review showing a complete mission with request, acknowledgement/readback, impact, correction, and closeout. Keep a short audio review artifact.
- [ ] Update the M224 model note, reference archive manifest/gallery, and third-party notices with the final tools, sources, settings, and review artifacts.

## Candidate OpenAI path

OpenAI documents `gpt-4o-mini-tts` through its text-to-speech endpoint for generating spoken audio from text. The endpoint accepts delivery instructions for qualities such as accent, emotional range, intonation, pace, and tone. The current guide recommends trying `marin` or `cedar` for quality and documents custom voices as a separate option with recording and availability requirements. This establishes OpenAI as a candidate to audition, not as a proven quality improvement for Riverfront's radio dialogue.

- [OpenAI text-to-speech documentation](https://developers.openai.com/api/docs/guides/text-to-speech)
- [OpenAI custom voices](https://developers.openai.com/api/docs/guides/text-to-speech#custom-voices)

## Game and reference links

- [Current M224 unit and audio notes](../model-notes/m224-light-mortar.md)
- [M224 original functional requirements and research](../model-notes/m224-original-requirements.md)
- [Voice and audio reference index, including video links and time ranges](../model-notes/m224-light-mortar.md#voice-and-audio-reference-index)
- [Archived radio preview](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/riverfront-mortar-radio-preview.wav)
- [Archived before-and-after handset mix](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-before-after.wav)
- [Current packaged mortar game mix](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/mortar-mission-mix.wav)


### Current iteration update — golden-source review and Qwen VoiceDesign 03

The user supplied three additional local MP3 references. Originals are archived intact, with six short listening cuts and clearly labeled local Faster-Whisper ASR drafts in the [golden-source excerpt set](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-reference-excerpts/README.md). The cuts cover CAS coordination, informal tactical reporting, fire-control/readback language, and a correction/Fire for Effect turn. ASR is uncertain in several cuts; it is a navigation aid, not verified wording. The request to assess intonation, squelch, radio coloration, and voices remains a direct listening task; numeric features and transcript text do not substitute for that review.

A small matched Qwen VoiceDesign iteration was generated and processed: the previous baseline plus close/dry, clipped/urgent, and measured/authoritative prompt directions. All used the same script and processing. The local proxy ranked the existing baseline highest (69.6/100 vs 61.4–66.0 for the new prompts); this is not a perceptual pass/fail and does not score natural reverb. See the [iteration 03 audition and reports](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-03-dry-voice/README.md). The next step remains user A/B judgment of the dry takes and radio-treated versions. Do not scale to a full voice bank until the user chooses a direction.


### User review checkpoint and audition 04

The user selected three Qwen VoiceDesign directions as candidate voice identities: baseline and close-dry are “quite good”; clipped-urgent is “very good.” Measured-authoritative was rejected and its generated audio and per-reference score reports were removed from the audition archive. The exact prompt, model, DSP chain, seeds where saved, audio, and the missing original baseline seed are documented in [selected voice checkpoint 01](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-checkpoints/qwen-voicedesign-selected-01/README.md).

The user's next requested changes are slower, less mechanical tempo; a clear spoken “Over” (remove “polar” from this sample); and realistic transmission/receive opening cues based on the supplied recordings. A small three-direction slower set and a clipped-urgent integration test were generated in [audition 04](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-04-slower-beeps/README.md), alongside ODA-951 source cuts at the first transmission and first reply. One single-tone TX and one double-pip RX cue are exploratory synthetic options. They are not represented as source-derived; direct human comparison is still needed before revising the sound design or scaling to other lines.

- [x] Save selected three-voice checkpoint and remove rejected measured-authoritative audio.
- [x] Generate corrected “Over” script with slower prompts and 0.93 time stretch.
- [x] Provide reference opening cuts and two low-cost cue concepts for human A/B.
- [ ] Get user judgment on slower voice samples and opening cues.
- [ ] Revise cue design from that judgment, then test it on multiple role voices before generating any full bank.


### Radio texture correction after audition 04

The user preferred audition 04's slower tempo/cadence but rejected its synthetic beep and found its radio effects weaker than the prior pass. The prior synthetic cue files were removed. A narrow-band signal scan of the Generation Kill 30:00 reference excerpt found repeatable ~1 kHz bursts immediately before at least two voice turns (about 6.42–6.54 s and 13.36–13.48 s in the cut). A third cue near 10.0 s is retained as a less certain example. These are signal detections, not subjective listening conclusions. The raw source openings and a speech-free 4.78–6.32 s between-turn interval are archived in audition 04.

The clipped-urgent extra-slow take has two matched renders with the same radio chain: one using the previous synthetic static, and one using the Generation Kill speech-free interval as a provisional bed. A third uses that bed plus a band-isolated source-derived ~1 kHz tone. The bed may contain ambient scene noise as well as hiss. These are now the small review set; no tone or bed is approved until the user listens to the source and samples. Preserve the previous approved audition 03 radio takes as baselines.


### Match the user's named audition 03 voice effects

The user clarified that the exact targets are the three approved audition 03 radio WAVs (baseline, close-dry, clipped-urgent). The previous attempt mistakenly used audition 02's stronger chain and made the voice too distorted. The current `target03` samples use audition 03's settings: 332–2,600 Hz bandpass, -25 dBFS threshold, 6:1 compression, +6 dB makeup, 1.4 soft clip, 8 kHz/8-bit companding, -45 dBFS static. They keep the slower clipped-urgent performance and the liked Generation Kill bed at -45 dBFS, with no beep and three source-tone gain variants.

- [x] Restore audition 03 radio settings from the three user-named reference WAVs.
- [x] Keep the approved slower cadence and Generation Kill bed level.
- [x] Provide a bounded three-level source-tone comparison.
- [ ] Have the user judge the corrected voice effect and choose beep gain.
