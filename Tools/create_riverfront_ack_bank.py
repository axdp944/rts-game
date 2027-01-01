"""Pre-bake an instant (<20 ms playback, 0% live GPU) locked Qwen3-TTS-1.7B-VoiceDesign
tactical acknowledgment bank for ModernCombatRTS.

Uses each unit's EXACT locked voice prompt and handset DSP from
Tools/RiverfrontAudio/voice_profiles.json so routine order readbacks (Move, Assault,
Take & Hold, Suppress, Smoke, Bound, Hold, Posture, Deploy/Undeploy) fire instantaneously
even while UE5 is rendering at high GPU load — reserving live Qwen3-4B + FasterQwen3TTS
for dynamic SitReps, landmark fallbacks, refusals, and proactive [F9] Squad Cortex calls.

Outputs 24 kHz 16-bit mono PCM WAVs + manifest.json to gitignored:
  Intermediate/RiverfrontVoiceAckBank/

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_riverfront_ack_bank.py
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import time
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import torch
from qwen_tts import Qwen3TTSModel

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from riverfront_radio_tts import (  # noqa: E402
    PLAYBACK_RATE,
    PROFILES_PATH,
    StreamingRadioHandset,
    format_radio_spoken,
)

ROOT = TOOLS_DIR.parent
OUT_DIR = ROOT / "Intermediate/RiverfrontVoiceAckBank"


@dataclass(frozen=True, slots=True)
class AckSpec:
    squad: str        # ALPHA, BRAVO, CHARLIE, LONGBOW, STEEL_RAIN, ROVER
    intent: str       # move_calm, move_urgent, assault, take_and_hold, bound, stealth, withdraw, suppress, smoke, hold, posture, treeline, house, wall, high_ground, mortar_deploy, mortar_undeploy, say_again
    take: int         # 1, 2
    urgent: bool
    caption: str


def build_specs() -> list[AckSpec]:
    specs: list[AckSpec] = []

    # Infantry squads (ALPHA, BRAVO, CHARLIE): full calm + urgent + landmark + tactical intent coverage
    for sq, spoken_name in (("ALPHA", "Alpha 1"), ("BRAVO", "Bravo 1"), ("CHARLIE", "Charlie 1")):
        specs.extend([
            AckSpec(sq, "move_calm", 1, False, f"{spoken_name}, solid copy, moving out. Out."),
            AckSpec(sq, "move_calm", 2, False, f"Roger Actual, {spoken_name} oscar mike. Out."),
            AckSpec(sq, "move_urgent", 1, True, f"{spoken_name}, copy, moving under fire! Out."),
            AckSpec(sq, "move_urgent", 2, True, f"{spoken_name}, roger, shifting now! Out."),
            AckSpec(sq, "move_treeline", 1, False, f"{spoken_name}, copy, moving to the treeline. Out."),
            AckSpec(sq, "move_house", 1, False, f"{spoken_name}, roger, moving to the compound. Out."),
            AckSpec(sq, "move_wall", 1, False, f"{spoken_name}, copy, taking cover on the wall. Out."),
            AckSpec(sq, "move_high_ground", 1, False, f"{spoken_name}, copy, moving to high ground. Out."),
            AckSpec(sq, "assault", 1, True, f"{spoken_name}, roger, engaging target now! Out."),
            AckSpec(sq, "assault", 2, True, f"{spoken_name}, copy, pushing in to engage! Out."),
            AckSpec(sq, "take_and_hold", 1, False, f"{spoken_name}, solid copy, taking and holding objective. Out."),
            AckSpec(sq, "take_and_hold", 2, False, f"{spoken_name}, roger, securing sector and digging in. Out."),
            AckSpec(sq, "bound", 1, False, f"{spoken_name}, copy, bounding overwatch now. Out."),
            AckSpec(sq, "stealth", 1, False, f"{spoken_name}, copy, going quiet, moving stealth. Out."),
            AckSpec(sq, "withdraw", 1, True, f"{spoken_name}, breaking contact, falling back! Out."),
            AckSpec(sq, "suppress", 1, True, f"{spoken_name}, laying down suppressive fire! Out."),
            AckSpec(sq, "suppress", 2, True, f"{spoken_name}, roger, pouring fire on target! Out."),
            AckSpec(sq, "smoke", 1, True, f"{spoken_name}, popping smoke now! Out."),
            AckSpec(sq, "hold", 1, False, f"{spoken_name}, solid copy, holding position. Out."),
            AckSpec(sq, "hold", 2, False, f"{spoken_name}, roger, holding here and pulling security. Out."),
            AckSpec(sq, "posture", 1, False, f"{spoken_name}, copy, shifting posture now. Out."),
            AckSpec(sq, "say_again", 1, False, f"Actual, {spoken_name}, say again last transmission. Over."),
        ])

    # US Sniper Team (LONGBOW 1) — quiet focused spotter cadence
    specs.extend([
        AckSpec("LONGBOW", "move_calm", 1, False, "Longbow 1, solid copy, relocating hide. Out."),
        AckSpec("LONGBOW", "move_treeline", 1, False, "Longbow 1, copy, setting up in the treeline. Out."),
        AckSpec("LONGBOW", "move_high_ground", 1, False, "Longbow 1, roger, moving to high ground overwatch. Out."),
        AckSpec("LONGBOW", "stealth", 1, False, "Longbow 1, copy, staying low and moving silent. Out."),
        AckSpec("LONGBOW", "assault", 1, False, "Longbow 1, target acquired, engaging. Out."),
        AckSpec("LONGBOW", "hold", 1, False, "Longbow 1, copy, holding hide and scanning. Out."),
        AckSpec("LONGBOW", "posture", 1, False, "Longbow 1, copy, adjusting ROE. Out."),
        AckSpec("LONGBOW", "say_again", 1, False, "Actual, Longbow 1, say again last. Over."),
    ])

    # Armor / Vehicle / Transport (ROVER)
    specs.extend([
        AckSpec("ROVER", "move_calm", 1, False, "Rover, solid copy, rolling out. Out."),
        AckSpec("ROVER", "assault", 1, False, "Rover, roger, rolling in to engage. Out."),
        AckSpec("ROVER", "hold", 1, False, "Rover, copy, halting on station. Out."),
        AckSpec("ROVER", "say_again", 1, False, "Actual, Rover, say again last. Over."),
    ])

    # Organic Light Mortar FDC (REDLEG) + Off-Map Heavy Artillery FDC (STEEL_RAIN) — both reuse locked F6_Deep_Command_FDC!
    specs.extend([
        AckSpec("REDLEG", "mortar_deploy", 1, False, "Actual, Redleg, setting up mortar tubes now, twenty seconds to hot. Out."),
        AckSpec("REDLEG", "mortar_undeploy", 1, False, "Actual, Redleg, packing mortar tubes for transport, twenty seconds. Out."),
        AckSpec("REDLEG", "move_calm", 1, False, "Redleg, solid copy, displacing mortar pit now. Out."),
        AckSpec("REDLEG", "hold", 1, False, "Redleg, copy, holding mortar position. Out."),
        AckSpec("STEEL_RAIN", "mortar_deploy", 1, False, "Actual, Steel Rain, setting up tubes now, twenty seconds to hot. Out."),
        AckSpec("STEEL_RAIN", "mortar_undeploy", 1, False, "Actual, Steel Rain, packing tubes for transport, twenty seconds. Out."),
        AckSpec("STEEL_RAIN", "move_calm", 1, False, "Steel Rain, solid copy, displacing gun line now. Out."),
        AckSpec("STEEL_RAIN", "hold", 1, False, "Steel Rain, copy, holding position. Out."),
        AckSpec("STEEL_RAIN", "artillery_adjust", 1, True, "Actual, Steel Rain, solid copy shift fire, next heavy barrage locked on corrected grid. Out."),
        AckSpec("STEEL_RAIN", "artillery_cancel", 1, False, "Actual, Steel Rain, check fire, check fire, heavy battery standing down. Out."),
    ])

    # Callsign-neutral Combined-Arms Task Force instant acks (spoken in lead unit's exact locked Qwen3-1.7B voice
    # so ANY custom Task Force callsign like Delta 4, Echo 2, Dagger 1 gets <20 ms zero-GPU acks with zero wrong callsign!)
    for sq in ("ALPHA", "BRAVO", "CHARLIE", "LONGBOW", "ROVER"):
        specs.extend([
            AckSpec(sq, "tf_move", 1, False, "Solid copy Actual, task force moving out. Out."),
            AckSpec(sq, "tf_assault", 1, True, "Roger Actual, task force moving to engage now! Out."),
            AckSpec(sq, "tf_take_and_hold", 1, False, "Solid copy Actual, moving to take and hold objective. Out."),
            AckSpec(sq, "tf_hold", 1, False, "Roger Actual, holding formation here. Out."),
            AckSpec(sq, "tf_withdraw", 1, True, "Copy Actual, breaking contact and falling back! Out."),
            AckSpec(sq, "tf_formed", 1, False, "Actual, task force linked up and on net. Over."),
            AckSpec(sq, "tf_flank", 1, True, "Actual, fixing contact, flanking element moving now. Out."),
            AckSpec(sq, "tf_reposition", 1, False, "Actual, shifting elements for better firing angles. Out."),
            AckSpec(sq, "tf_support_fire", 1, True, "Actual, bringing organic fire support onto target now. Out."),
            AckSpec(sq, "tf_arty_call", 1, True, "Actual, calling Steel Rain heavy artillery on hostile grid now! Out."),
            AckSpec(sq, "tf_arty_shift", 1, True, "Actual, shifting Steel Rain next heavy barrage onto surviving hostiles! Out."),
            AckSpec(sq, "tf_screen", 1, True, "Actual, threat to support element, escorts shifting to screen! Over."),
            AckSpec(sq, "tf_mortar_pack", 1, False, "Actual, mortars packing up to displace behind frontline. Out."),
            AckSpec(sq, "tf_mortar_move", 1, False, "Actual, mortars displacing to rear cover position. Out."),
            AckSpec(sq, "tf_mortar_deploy", 1, False, "Actual, mortars in rear cover, laying tubes now. Out."),
            AckSpec(sq, "tf_breaking_contact", 1, True, "Actual, heavy pressure, popping smoke and breaking contact! Over."),
        ])
    return specs


def load_persona_configs() -> dict[str, tuple[str, str, tuple[float, ...], int]]:
    data = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))
    units = data["units"]
    cff = units["us_mortar_cff_radio"]
    squad = units["us_infantry_squad_chatter"]["voices"]
    spotter = units["us_sniper_spotter_qwen"]["voices"]["VOICE_SPOTTER"]
    hs_obs = tuple(float(x) for x in cff["handsets_dsp"]["observer"])
    hs_fdc = tuple(float(x) for x in cff["handsets_dsp"]["fdc"])
    hs_bravo = tuple(float(x) for x in units["us_mortar_radio"]["handsets_dsp"]["Bravo"])
    hs_charlie = tuple(float(x) for x in units["us_mortar_radio"]["handsets_dsp"]["Charlie"])

    return {
        "ALPHA": (cff["voices"]["O1_Gravelly_Veteran_JTAC"]["instruct"], squad["VOICE_ALPHA"], hs_obs, 8101),
        "BRAVO": (cff["voices"]["O4_Deep_Senior_NCO"]["instruct"], squad["VOICE_BRAVO"], hs_bravo, 8104),
        "CHARLIE": (cff["voices"]["O5_Southern_JTAC"]["instruct"], squad["VOICE_CHARLIE"], hs_charlie, 8105),
        "LONGBOW": (spotter, spotter, hs_obs, 8301),
        "ROVER": (cff["voices"]["O4_Deep_Senior_NCO"]["instruct"], cff["voices"]["O4_Deep_Senior_NCO"]["instruct"], hs_fdc, 8401),
        "REDLEG": (cff["voices"]["F6_Deep_Command_FDC"]["instruct"], cff["voices"]["F6_Deep_Command_FDC"]["instruct"], hs_fdc, 8207),
        "STEEL_RAIN": (cff["voices"]["F6_Deep_Command_FDC"]["instruct"], cff["voices"]["F6_Deep_Command_FDC"]["instruct"], hs_fdc, 8206),
    }


def clip_filename(spec: AckSpec) -> str:
    return f"{spec.squad}_{spec.intent}_{spec.take:02d}.wav"


def is_valid_wav(path: Path) -> bool:
    if not path.is_file() or path.stat().st_size < 4000:
        return False
    try:
        with wave.open(str(path), "rb") as wf:
            return wf.getnchannels() == 1 and wf.getsampwidth() == 2 and wf.getframerate() == PLAYBACK_RATE and wf.getnframes() > 4800
    except Exception:
        return False


def write_wav_atomic(path: Path, pcm16: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp.wav")
    with wave.open(str(tmp), "wb") as wf:
        wf.setparams((1, 2, PLAYBACK_RATE, 0, "NONE", "not compressed"))
        wf.writeframes(pcm16.tobytes())
    os.replace(tmp, path)


def main() -> None:
    parser = argparse.ArgumentParser(description="Bake instant locked Qwen3-TTS-1.7B ack WAV bank.")
    parser.add_argument("--batch-size", type=int, default=8, help="GPU batch size (default 8)")
    parser.add_argument("--force", action="store_true", help="Regenerate existing WAVs")
    args = parser.parse_args()

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    specs = build_specs()
    personas = load_persona_configs()

    # Always write manifest so runtime knows exact captions for every pre-baked file
    manifest = {
        "sample_rate": PLAYBACK_RATE,
        "clips": [
            {
                "squad": s.squad,
                "intent": s.intent,
                "take": s.take,
                "urgent": s.urgent,
                "caption": s.caption,
                "file": clip_filename(s),
            }
            for s in specs
        ],
    }
    (OUT_DIR / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")

    pending = [s for s in specs if args.force or not is_valid_wav(OUT_DIR / clip_filename(s))]
    if not pending:
        print(f"[ACK-BANK] All {len(specs)} locked Qwen3-1.7B clips already cached in {OUT_DIR}", flush=True)
        return

    pending.sort(key=lambda s: len(s.caption))
    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.float16 if device.startswith("cuda") else torch.float32
    model_id = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
    print(f"[ACK-BANK] Loading {model_id} ({dtype}) to bake {len(pending)}/{len(specs)} clips (batch={args.batch_size})...", flush=True)
    t_all = time.perf_counter()
    model = Qwen3TTSModel.from_pretrained(model_id, device_map=device, dtype=dtype)

    done = len(specs) - len(pending)
    bs = max(1, args.batch_size)
    for start in range(0, len(pending), bs):
        batch = pending[start : start + bs]
        texts = [format_radio_spoken(s.caption) for s in batch]
        instructs = []
        for s in batch:
            calm_i, urg_i, _hs, _seed = personas[s.squad]
            instructs.append(urg_i if s.urgent else calm_i)
        langs = ["English"] * len(batch)
        b_seed = 9200 + start * 17
        torch.manual_seed(b_seed)
        np.random.seed(b_seed)
        wavs, sr = model.generate_voice_design(text=texts, language=langs, instruct=instructs)
        for s, raw in zip(batch, wavs):
            _ci, _ui, hs, base_seed = personas[s.squad]
            digest = hashlib.sha256(clip_filename(s).encode("utf-8")).digest()
            c_seed = base_seed + (int.from_bytes(digest[:4], "little") % 50000)
            dsp = StreamingRadioHandset(hs, seed=c_seed, rate=PLAYBACK_RATE)
            pcm = np.concatenate([dsp.key_in_packet(), dsp.process_chunk(raw, int(sr)), dsp.key_out_packet()])
            out_path = OUT_DIR / clip_filename(s)
            write_wav_atomic(out_path, pcm)
            done += 1
            print(f"[ACK-BANK] [{done:2d}/{len(specs)}] {out_path.name} ({len(pcm)/PLAYBACK_RATE:.2f}s)", flush=True)

    print(f"[ACK-BANK] DONE: {len(specs)} locked Qwen3-1.7B clips ready in {time.perf_counter() - t_all:.1f}s -> {OUT_DIR}", flush=True)


if __name__ == "__main__":
    main()
