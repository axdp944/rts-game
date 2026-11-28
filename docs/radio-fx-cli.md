# `radio_fx.py` Windows CLI

`radio_fx.py` has three explicit stages: it measures a reference recording, prepares clean dry speech, and then applies handset DSP. `run` executes all three stages. The analysis is audio-signal based; it does not infer acoustic qualities from a transcript.

## Windows PowerShell setup

Use Python 3.11 or newer. FFmpeg is needed to decode MP3 files when libsndfile cannot read them and to export MP3 output.

```powershell
py -3.11 -m venv .venv-radio-fx
.\.venv-radio-fx\Scripts\Activate.ps1
python -m pip install --upgrade pip
python -m pip install -r requirements.txt
```

Check whether FFmpeg is available:

```powershell
Get-Command ffmpeg
ffmpeg -version
```

If `Get-Command` cannot find it, install a Windows FFmpeg build (for example, with `winget install Gyan.FFmpeg.Shared`), ensure its `bin` directory is on `PATH`, then open a new PowerShell window and run the checks again. WAV analysis and output use `soundfile`; the MP3 fallback uses `pydub` and FFmpeg.

## Three-stage workflow

### 1. Analyze the reference

```powershell
python .\radio_fx.py analyze `
  --reference "C:\Audio\gwot-radio-reference.mp3" `
  --profile .\radio_profile.json `
  --noise-out .\reference_static.wav
```

The profile records RMS loudness and frame-level dynamics, peak/clipping rates, estimated noise floor, spectral energy roll-offs, recommended band edges, speech-activity regions, pause lengths, onset rate, a syllable-nucleus-rate proxy, and a `librosa.yin` pitch estimate. Prosody calculations use up to 45 seconds of detected speech to keep longer reference analyses practical. Noise/static characteristics are measured from the quietest usable non-speech region; that region is written to a WAV only when `--noise-out` is supplied and a measurable bed exists. If no usable slice exists, processing generates band-limited pink-ish static instead.

The speech gate is an adaptive RMS threshold. Onset counts, syllable-like envelope peaks, and pitch values are estimates, not ground truth. Music, distant speech, wind, dense static, or heavy compression can confuse the gate and prosody estimates. Listen to the source and treat the profile as measured guidance, not a substitute for review.

### 2. Prepare dry speech

To use an existing clean voice recording, convert it to a dry mono WAV without radio DSP:

```powershell
python .\radio_fx.py synthesize `
  --input-audio "C:\Audio\clean-voice.mp3" `
  --profile .\radio_profile.json `
  --output .\dry_voice.wav
```

For text, pass `--text` or `--script` and a Python TTS backend module. The module must expose `synthesize(text: str, output_path: Path, profile: dict) -> None` and write a clean WAV to `output_path`. The complete analysis profile is passed to the backend so it can apply pacing, pauses, and emphasis tags appropriate to its TTS model. The CLI keeps those backend-specific controls outside the radio effects stage.

```powershell
python .\radio_fx.py synthesize `
  --script .\call_for_fire.txt `
  --tts-backend .\my_tts_backend.py `
  --profile .\radio_profile.json `
  --output .\dry_voice.wav
```

### 3. Process as tactical radio

```powershell
python .\radio_fx.py process `
  --input .\dry_voice.wav `
  --profile .\radio_profile.json `
  --noise .\reference_static.wav `
  --output .\radio_out.wav `
  --mp3 .\radio_out.mp3
```

`--mp3` is optional and requires FFmpeg on `PATH`. The processor uses the profile's recommended band edges and applies compression with attack/release smoothing, soft saturation, an 8 kHz resampling/companding pass, a ducked noise bed, short PTT clicks, and a squelch tail. Speech gaps longer than `--transmission-gap` (default 0.9 seconds) are treated as separate keyed transmissions. Process controls such as `--low-cut`, `--high-cut`, `--threshold`, `--ratio`, `--makeup`, `--overdrive`, `--speech-rate`, `--crunch-rate`, `--bit-depth`, `--static-dbfs`, and `--seed` can override defaults. `--speech-rate` uses pitch-preserving time stretch and defaults to `1.0` (unchanged).

## Local evaluation and auto-tuning

Evaluation and auto-tuning run locally. They do not use an OpenAI API key, ChatGPT subscription authentication, or a remote judge. Install the extra packages in the same virtual environment as `radio_fx.py`:

```powershell
python -m pip install -r .\requirements-local-judge.txt
```

PyTorch installs its default Windows wheel. Use the [official PyTorch installer selector](https://pytorch.org/get-started/locally/) if you want a CUDA-enabled wheel for your GPU; `--clap-device auto` selects CUDA when available and otherwise uses CPU. The first evaluation downloads `laion/clap-htsat-unfused` model files into the Hugging Face cache; later evaluations load those cached files locally. After the download, inference itself is offline.

```powershell
python .\radio_fx.py evaluate `
  --reference "C:\Audio\gwot-radio-reference.mp3" `
  --output .\radio_fx_output\radio_out.wav `
  --report .\radio_fx_output\eval_report.json
```

The report contains the CLAP raw audio embedding cosine, CLAP similarity against positive radio descriptors versus clean studio TTS descriptors, local acoustic comparisons (MFCC, spectral centroid/roll-off, crest factor and loudness range), and heuristic prosody similarity (pitch variation, speech-rate proxy, and short-term RMS variation). CLAP is a semantic similarity model, not a listening model trained to rate convincing acting. Comparing different words, speakers, durations, and recording conditions can make reference-audio cosine especially weak. The weighted `perceptual_score` is a rough iteration-ranking proxy, not a validated realism score or a substitute for listening; each component and its assumptions are reported separately.

To run local evaluation at the end of the regular pipeline, add `--eval`:

```powershell
python .\radio_fx.py run `
  --reference "C:\Audio\gwot-radio-reference.mp3" `
  --target-audio "C:\Audio\clean-voice.wav" `
  --output-dir .\radio_fx_output `
  --eval
```

`--judge-segment-seconds` controls CLAP window size (maximum 10 seconds); `--clap-max-segments` sets the maximum evenly spaced windows from each file (default 8). `--clap-device cpu|cuda|auto` selects local hardware and `--clap-model` can point at a locally cached or downloaded compatible model.

For bounded deterministic refinement, add `--auto-tune N` (1–10). Synthesis runs once, then each iteration reprocesses the same dry voice and evaluates it locally. Low CLAP radio-texture scores make small bounded changes to filter edges, overdrive, and static level. Low prosody scores compare measured pacing to the reference and adjust speech playback rate and compression in small steps. The loop stops if an iteration scores below the best prior result and retains the highest-scoring candidate. The current settings and the latest score are saved in `radio_profile.json`. Each iteration is preserved under `iterations/iteration-XX/`; root outputs are selected from the highest-scoring iteration. `--target-score` uses a 0–100 heuristic scale and defaults to 75. These controls can change DSP and playback rate, but cannot create more natural emotional acting in the underlying performance. Listen to candidate iterations and keep the best result by ear.

```powershell
python .\radio_fx.py run `
  --reference "C:\Audio\gwot-radio-reference.mp3" `
  --script .\call_for_fire.txt `
  --tts-backend .\my_tts_backend.py `
  --output-dir .\radio_fx_output `
  --auto-tune 3 `
  --target-score 75
```

## End-to-end run

With an existing dry speech recording:

```powershell
python .\radio_fx.py run `
  --reference "C:\Audio\gwot-radio-reference.mp3" `
  --target-audio "C:\Audio\clean-voice.wav" `
  --output-dir .\radio_fx_output `
  --mp3
```

With a script and a TTS backend:

```powershell
python .\radio_fx.py run `
  --reference "C:\Audio\gwot-radio-reference.mp3" `
  --script .\call_for_fire.txt `
  --tts-backend .\my_tts_backend.py `
  --output-dir .\radio_fx_output
```

The output directory contains `radio_profile.json`, `reference_noise.wav` when a usable reference segment exists, `dry_voice.wav`, and `radio_out.wav` (plus MP3 when requested). The `dry_voice.wav` is always kept separate from radio degradation.

## Backend interface

Example minimal backend shape:

```python
from pathlib import Path

def synthesize(text: str, output_path: Path, profile: dict) -> None:
    # Call a local or hosted TTS system here. Keep output clean and dry.
    # Use profile["analysis"]["prosody"] for pacing guidance if useful.
    # Write a mono or stereo WAV to output_path.
    ...
```

The CLI does not bundle or select a TTS provider. This lets the project compare speech models independently from the radio DSP and replace the speech backend without changing reference analysis or processing.
