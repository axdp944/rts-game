"""Render original Riverfront dialogue with directed Qwen3-TTS performances and a simulated handheld radio channel."""

import argparse
from pathlib import Path
import wave

import numpy as np
import torch
from scipy.signal import resample_poly, iirpeak, lfilter
from qwen_tts import Qwen3TTSModel


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Intermediate/RiverfrontSources/MortarRadio"
MODEL = ROOT / "Intermediate/RiverfrontMortarSound/qwen"

OBSERVERS = {
    "Request": ("Mortar One? {squad}. We could use a hand here.", "{squad} here. See our mark? We need you.", "One, it's {squad}. Got a mark for you."),
    "Adjust": ("Saw it. Little wide of our mark.", "Hang on. That's off the mark.", "I see it now. Bit wide."),
    "Keep": ("Yeah. Right there.", "That's the spot. Stay there.", "Got eyes. That one's good."),
    "Lost": ("Wait, wait. Lost sight of it.", "Can't see it anymore. Hold up.", "Hang on. Lost it."),
}
SECTION = {
    "Confirm": ("Yeah, we've got you.", "Copy. Stand by.", "Got your mark. One second."),
    "Away": ("Round away.", "It's away.", "One's on the way."),
    "ConfirmAdjust": ("Copy. We'll move it.", "Got it. Moving now.", "Okay. Got the change."),
    "ConfirmKeep": ("Copy that.", "Yeah, same spot.", "Understood. Staying there."),
    "Finish": ("That's it from us.", "Last one's down. We're clear.", "We're clear here."),
    "Hold": ("We can wait.", "Copy. We'll wait.", "Yeah. Holding here."),
    "Cancel": ("Copy. We're done.", "Stopping here.", "Okay, we're off it."),
}

# Direction changes the performance before the signal goes through the handset.
CAST = {
    "Alpha": ("Ryan", "American English. Low, chesty and slightly hoarse. A field leader talking over his shoulder to one colleague. Put weight on the last important word."),
    "Bravo": ("Vivian", "Conversational English. A field leader speaking quietly but firmly into a mic. Dry, alert delivery, quick starts and a falling cadence."),
    "Charlie": ("Aiden", "American English. A young field leader catching his breath outdoors. Speak in short uneven bursts, then drop your voice at the end. Understated urgency."),
    "Section": ("Uncle_Fu", "Conversational English. A seasoned radio operator, low and unhurried. Make it sound like an offhand answer to a person who just spoke. Compact and matter of fact."),
}
DIRECTION = {
    "Request": "Get their attention, take a beat, then ask.",
    "Adjust": "React to something you just noticed. Stress the correction.",
    "Keep": "Brief spontaneous confirmation. A little relief.",
    "Lost": "Interrupt yourself, suddenly concerned.",
    "Away": "Quick heads up to a colleague.",
    "Finish": "The tension has gone out of your voice.",
}
TAKES = ("Quiet, close to the microphone.", "Brisk. Give the first word a little emphasis.", "Take a short breath between thoughts.")

# Lower edge, upper edge, microphone presence band, drive, and receiver noise.
# The section desk and three field handsets should be recognizable across takes.
HANDSETS = {
    "Alpha":   (360, 3250, 1760, 1.50, .009),
    "Bravo":   (510, 2850, 1330, 1.75, .013),
    "Charlie": (430, 3100, 2020, 1.65, .011),
    "Section": (290, 3550, 1530, 1.22, .005),
}


def bandpass(signal, rate, low, high):
    # Windowed sinc, with unity gain in the passband.
    taps = np.arange(-96, 97)
    def lowpass(edge):
        kernel = np.sinc(2 * edge * taps / rate) * np.hamming(len(taps))
        return kernel / kernel.sum()
    return np.convolve(signal, lowpass(high) - lowpass(low), mode="same")


def radioise(data, rate, speaker, seed):
    rng = np.random.default_rng(seed)
    low, high, presence, drive, floor = HANDSETS[speaker]
    dry = np.asarray(data, dtype=float) / 32768
    active = np.flatnonzero(np.abs(dry) > .003)
    if not active.size:
        raise ValueError(f"Silent radio take from {speaker}")
    # Key the carrier around the utterance. Preserve quiet word onsets and endings.
    dry = dry[max(0, active[0] - round(.045 * rate)):active[-1] + round(.07 * rate)]
    voice = bandpass(dry, rate, low, high * rng.uniform(.97, 1.03))
    voice += .55 * bandpass(voice, rate, presence - 400, presence + 400)

    # A close microphone loads up on stressed syllables and recovers between words.
    step = round(rate * .010)
    starts = np.arange(0, len(voice), step)
    rms = np.sqrt(np.add.reduceat(voice ** 2, starts) / np.minimum(step, len(voice) - starts))
    gain = 1.0
    gains = []
    for level in rms:
        target = np.clip(.105 / max(level, .015), .60, 2.6)
        gain += (.55 if target < gain else .065) * (target - gain)
        gains.append(gain)
    axis = np.arange(len(voice))
    voice *= np.interp(axis, starts + step / 2, gains)
    voice = .78 * np.tanh(drive * 2.3 * voice)
    voice = bandpass(voice, rate, low * .85, high)

    lead = round(rate * rng.uniform(.040, .075))
    tail = round(rate * rng.uniform(.065, .125))
    packet = np.pad(voice, (lead, tail))
    t = np.arange(len(packet)) / rate
    end = (len(packet) - 1) / rate
    release = (lead + len(voice)) / rate
    # The open-channel floor recedes under speech. A short squelch burst marks release.
    activity = np.interp(t, (lead + starts + step / 2) / rate, rms, left=0, right=0)
    hiss = bandpass(rng.standard_normal(len(t)), rate, 1100, high + 850)
    noise_gain = floor / (1 + 15 * activity)
    noise_gain += .08 * np.exp(-t / .012)
    noise_gain += np.where(t >= release, .10 * np.exp(-np.maximum(0, t - release) / .024), 0)
    packet += hiss * noise_gain
    packet += .105 * np.cos(2 * np.pi * 635 * t) * np.exp(-t / .004)
    packet *= np.clip(np.minimum(t / .0015, (end - t) / .009), 0, 1)
    return np.rint(np.clip(packet, -.97, .97) * 32767).astype("<i2")


def receiver_output(pcm, rate, speaker):
    """Render the small receiver speaker after the keyed transmission."""
    # An 8 kHz voice channel rounds off sibilants and puts a little grain in quiet speech.
    divisor = int(np.gcd(rate, 8000))
    narrow = resample_poly(pcm.astype(float) / 32768, 8000 // divisor, rate // divisor)
    code = np.sign(narrow) * np.log1p(255 * abs(narrow)) / np.log(256)
    code = np.rint(np.clip(code, -1, 1) * 127) / 127
    signal = np.sign(code) * np.expm1(abs(code) * np.log(256)) / 255
    resonance = HANDSETS[speaker][2]
    b, a = iirpeak(resonance, 2.0, fs=8000)
    cone = .78 * signal + .47 * lfilter(b, a, signal)
    out = resample_poly(cone, rate // divisor, 8000 // divisor)[:len(pcm)]
    return np.rint(np.clip(out, -.965, .965) * 32767).astype("<i2")


def write_wave(path, pcm, rate):
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        output.writeframes(pcm.tobytes())


def generate(model_path, local_only, retakes):
    SOURCE.mkdir(parents=True, exist_ok=True)
    model = Qwen3TTSModel.from_pretrained(str(model_path), device_map="cuda:0",
                                           dtype=torch.float16, attn_implementation="sdpa")
    local_dir = SOURCE.parent / "Mortar"
    local_dir.mkdir(exist_ok=True)
    for take, text in enumerate(("There it is.", "You see that?", "Yeah, I see it."), 1):
        if retakes:
            continue
        torch.manual_seed(255 + take)
        waves, rate = model.generate_custom_voice(text=text, language="English", speaker="Ryan",
            instruct="A nearby teammate talking across to a friend outside. Slightly breathless, spontaneous American English, conversational and quick.", max_new_tokens=75)
        dry = np.asarray(waves[0])
        active = np.flatnonzero(abs(dry) > .003)
        dry = dry[max(0, active[0] - int(.025 * rate)):active[-1] + int(.09 * rate)]
        write_wave(local_dir / f"SW_MortarLocal{take:02d}.wav", np.rint(dry / max(abs(dry)) * 26000).astype("<i2"), rate)
    if local_only:
        return
    lookup = []
    # Render the common request/reply first so the two performances can be auditioned together.
    for speaker in ("Charlie", "Section", "Alpha", "Bravo"):
        preset, character = CAST[speaker]
        bank = SECTION if speaker == "Section" else OBSERVERS
        for event, phrases in bank.items():
            for take, phrase in enumerate(phrases, 1):
                text = phrase.format(squad=speaker)
                name = f"SW_MR_{speaker}_{event}_{take:02d}"
                if speaker == "Bravo" and event == "Request":
                    text = ("Mortar One, this is Bravo. Need a hand.", "Bravo here. We need support.", "This is Bravo. Got a mark for you.")[take - 1]
                lookup.append(f'    {{TEXT("{speaker}"), EMortarRadioEvent::{event}, TEXT("{name}"), TEXT("{text}")}},')
                if retakes and name not in retakes:
                    continue
                direction = " ".join((character, DIRECTION.get(event, "Give a short, conversational reply."), TAKES[take - 1]))
                seed = 7128 + len(lookup)
                torch.manual_seed(seed)
                waves, rate = model.generate_custom_voice(text=text, language="English", speaker=preset,
                                                         instruct=direction, max_new_tokens=140)
                dry = np.asarray(waves[0])
                if not np.isfinite(dry).all() or np.max(np.abs(dry)) < .01:
                    raise ValueError(f"Invalid performance for {name}")
                pcm = np.rint(np.clip(dry, -1, 1) * 32767).astype("<i2")
                signal = radioise(pcm, rate, speaker, seed)
                write_wave(SOURCE / f"{name}.wav", receiver_output(signal, rate, speaker), rate)
                print(f"{name} {len(signal) / rate:.2f}s", flush=True)

    header = ROOT / "Source/ModernCombatRTS/RiverfrontMortarRadioLines.inl"
    header.write_text("// Generated by Tools/create_riverfront_mortar_radio.py.\n" + "\n".join(lookup) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", type=Path, default=MODEL)
    parser.add_argument("--local-only", action="store_true")
    parser.add_argument("--retake", action="append", default=[], help="Re-render a named cue in an existing bank")
    args = parser.parse_args()
    generate(args.model, args.local_only, set(args.retake))
