# M224 radio FX evaluation trial 01

## What was compared

I ran three `radio_fx.py process` variants on the same dry Qwen Ryan observer line, then ran `radio_fx.py evaluate` against the archived *Call for Fire – 81mm Mortars* audio. The source voice is the matched Qwen control from [voice approach audition 01](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-01/README.md). The MP3 and the previous radio profile/noise extraction remain in the M224 archive.

| Candidate | Settings | Local score |
| --- | --- | ---: |
| Reference profile | 220–2600 Hz; threshold −25 dBFS; ratio 6:1; makeup +6 dB; drive 1.65; static −45 dBFS | 66.7/100 |
| Cleaner voice | 280–3000 Hz; threshold −27 dBFS; ratio 4.5:1; makeup +4 dB; drive 1.15; static −45 dBFS | 88.9/100 |
| Rougher handset | 360–3250 Hz; threshold −25 dBFS; ratio 6:1; makeup +6 dB; drive 1.5; static −42 dBFS | 77.8/100 |

Each score is the fraction of nine acoustic comparison heuristics that passed their current thresholds. Candidate 02 had the closest measured spectral centroid and roll-off of the three, but all candidates showed substantial loudness-range differences. MFCC cosine passed for all three and is weakly discriminative here. The comparison is especially limited because the reference is a 164-second multi-speaker recording and the generated take is a short, different line; the measurements are not aligned by utterance or speaker. These scores only count threshold passes and do not establish which voice sounds more authentic, urgent, or convincing.

## Artifacts and reproduction

The [review gallery](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/radio-fx-eval-trial-01/README.md) contains each processed WAV and its JSON report. Recreate the comparison with the archived reference MP3, `qwen_current_dry.wav`, the profile and extracted noise sample listed in that gallery, and `radio_fx.py process` using the settings above, followed by `radio_fx.py evaluate` for each output.

## Limitations and next step

This first trial predates the local CLAP evaluator, so its scores are the pass-count acoustic heuristic only. They are not a listening judgment. `radio_fx.py` now includes local CLAP, acoustic/prosody scoring, and bounded `--auto-tune`; see [voice audition 02](../../ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-02-local-tuned/README.md) for a matched comparison and tuned short sample. The later score is still only a proxy; the sample awaits direct user review.
