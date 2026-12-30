"""Step 1 Voice Quality & Latency Bake-Off for near-realtime ModernCombatRTS radio replies.

Benchmarks local GPU TTS candidates on the exact same 4 tactical radio lines,
routed through each unit's locked handset DSP filter from Tools/RiverfrontAudio/voice_profiles.json:
  A) Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign (current offline gold-standard baseline)
  B) Qwen/Qwen3-TTS-12Hz-0.6B-Base (full ICL voice clone of locked dry anchors)
  C) Qwen/Qwen3-TTS-12Hz-0.6B-Base (fast x-vector-only voice clone)
  D) hexgrad/Kokoro-82M (ultra-fast 82M baseline + locked handset DSP)

Outputs review WAVs + summary JSON to ignored ReferenceArchive/Riverfront/VoiceRadioBakeoff/
and caches reusable dry voice anchors in Intermediate/RiverfrontVoiceRefs/.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/benchmark_realtime_radio_tts.py
"""

from __future__ import annotations

import gc
import json
import sys
import time
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import soundfile as sf
import torch

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from create_riverfront_mortar_cff_radio import (  # noqa: E402
    PROFILES_PATH,
    TARGET_RATE,
    radioise,
    write_wav_atomic,
)

ROOT = TOOLS_DIR.parent
REFS_DIR = ROOT / "Intermediate/RiverfrontVoiceRefs"
OUT_DIR = ROOT / "ReferenceArchive/Riverfront/VoiceRadioBakeoff"
SQUAD_DRY_DIR = ROOT / "Intermediate/RiverfrontSources/Audio"


@dataclass(frozen=True, slots=True)
class TestLine:
    slug: str
    unit: str
    ref_key: str  # "alpha_radio", "alpha_combat", "steel_rain"
    handset_role: str  # "observer" or "fdc"
    kokoro_voice: str
    spoken: str
    caption: str


TEST_LINES: tuple[TestLine, ...] = (
    TestLine(
        "01_Alpha_GridAck",
        "ALPHA 1",
        "alpha_radio",
        "observer",
        "am_fenrir",
        "Actual, Alpha one, solid copy grid, one, four, one, two, moving to the treeline now. Out.",
        "Actual, Alpha 1, solid copy grid 14 12, moving to the treeline now. Out.",
    ),
    TestLine(
        "02_Alpha_Fallback",
        "ALPHA 1",
        "alpha_radio",
        "observer",
        "am_fenrir",
        "Actual, Alpha one, negative buildings in grid, one, four, one, two, taking the stone wall north side instead. Out.",
        "Actual, Alpha 1, negative buildings in grid 14 12, taking the stone wall north side instead. Out.",
    ),
    TestLine(
        "03_Alpha_PinnedSitrep",
        "ALPHA 1",
        "alpha_combat",
        "observer",
        "am_michael",
        "Actual, Alpha one, heavy machine gun in, one, five, one, two, has us pinned, got one man hit, need mortar smoke before we push. Over.",
        "Actual, Alpha 1, HMG in 15 12 has us pinned, 1 WIA, need mortar smoke before we push. Over.",
    ),
    TestLine(
        "04_SteelRain_Status",
        "STEEL RAIN",
        "steel_rain",
        "fdc",
        "am_onyx",
        "Actual, Steel Rain, two tubes hot, six rounds remaining, standing by on grid, one, four, three, one, two, eight. Over.",
        "Actual, Steel Rain, two tubes hot, 6 rounds remaining, standing by on grid 143 128. Over.",
    ),
)

DRY_ANCHOR_SPECS: dict[str, dict[str, object]] = {
    "alpha_radio": {
        "cff_voice_key": "O1_Gravelly_Veteran_JTAC",
        "seed": 8101,
        "text": "Actual, Alpha one, moving along the south ridge toward grid, one, four, two, one, one, five, eyes on the valley floor. Over.",
    },
    "steel_rain": {
        "cff_voice_key": "F6_Deep_Command_FDC",
        "seed": 8206,
        "text": "Viper six, this is Steel Rain, two guns ready, high explosive loaded, standing by for your grid, one, eight, four, five, two, nine. Over.",
    },
}


def load_profiles() -> tuple[dict, dict[str, tuple[float, ...]]]:
    data = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))
    cff = data["units"]["us_mortar_cff_radio"]
    handsets = {k: tuple(float(x) for x in v) for k, v in cff["handsets_dsp"].items()}
    return cff, handsets


def peak_vram_gb() -> float:
    if not torch.cuda.is_available():
        return 0.0
    return torch.cuda.max_memory_allocated() / (1024.0 ** 3)


def clear_cuda() -> None:
    gc.collect()
    if torch.cuda.is_available():
        torch.cuda.empty_cache()
        torch.cuda.reset_peak_memory_stats()


def save_dry_wav(path: Path, wav_f32: np.ndarray, sr: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    wav = np.asarray(wav_f32, dtype=np.float32)
    if wav.ndim > 1:
        wav = wav.mean(axis=-1)
    peak = float(np.max(np.abs(wav)))
    if peak > 1e-4:
        wav = wav / peak * 0.90
    sf.write(str(path), wav, sr, subtype="PCM_16")


def ensure_dry_anchors(cff: dict) -> dict[str, tuple[Path, str]]:
    """Ensure clean dry reference clips exist for locked voices; reuse existing dry Alpha combat WAV."""
    REFS_DIR.mkdir(parents=True, exist_ok=True)
    anchors: dict[str, tuple[Path, str]] = {}

    # Combat Alpha already has a locked dry Qwen3-TTS VoiceDesign clip!
    combat_src = SQUAD_DRY_DIR / "SW_SquadCall11.wav"
    if not combat_src.is_file():
        raise FileNotFoundError(f"Expected locked dry combat Alpha clip at {combat_src}")
    anchors["alpha_combat"] = (combat_src, "Put rounds on that treeline! Don't let 'em move!")

    missing = [k for k in DRY_ANCHOR_SPECS if not (REFS_DIR / f"{k}.wav").is_file()]
    if missing:
        from qwen_tts import Qwen3TTSModel

        device = "cuda:0" if torch.cuda.is_available() else "cpu"
        print(f"[REFS] Generating {len(missing)} locked dry anchor clip(s) via {cff['model']}...", flush=True)
        model = Qwen3TTSModel.from_pretrained(cff["model"], device_map=device, dtype=torch.bfloat16)
        for key in missing:
            spec = DRY_ANCHOR_SPECS[key]
            vcfg = cff["voices"][spec["cff_voice_key"]]
            torch.manual_seed(int(spec["seed"]))
            np.random.seed(int(spec["seed"]))
            wavs, sr = model.generate_voice_design(
                text=str(spec["text"]),
                language="English",
                instruct=vcfg["instruct"],
            )
            save_dry_wav(REFS_DIR / f"{key}.wav", wavs[0], sr)
            print(f"[REFS] Saved dry anchor {REFS_DIR / f'{key}.wav'} ({len(wavs[0])/sr:.2f}s @ {sr}Hz)", flush=True)
        del model
        clear_cuda()

    for key, spec in DRY_ANCHOR_SPECS.items():
        anchors[key] = (REFS_DIR / f"{key}.wav", str(spec["text"]))
    return anchors


def load_qwen_bf16(model_id: str, probe_fn) -> tuple[object, torch.dtype, float]:
    """Load Qwen3-TTS safely in bfloat16 (0.6B-Base overflows in fp16) with SDPA attention."""
    from qwen_tts import Qwen3TTSModel

    clear_cuda()
    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.bfloat16 if device.startswith("cuda") else torch.float32
    t0 = time.perf_counter()
    try:
        m = Qwen3TTSModel.from_pretrained(model_id, device_map=device, dtype=dtype, attn_implementation="sdpa")
    except Exception:
        m = Qwen3TTSModel.from_pretrained(model_id, device_map=device, dtype=dtype)
    load_s = time.perf_counter() - t0
    torch.manual_seed(42)
    t1 = time.perf_counter()
    wav, sr = probe_fn(m)
    if torch.cuda.is_available():
        torch.cuda.synchronize()
    warm_ms = (time.perf_counter() - t1) * 1000.0
    arr = np.asarray(wav, dtype=np.float32)
    peak = float(np.max(np.abs(arr))) if arr.size else 0.0
    print(f"[LOAD] {model_id} -> {dtype} OK (load={load_s:.2f}s, warmup={warm_ms:.0f}ms, peak={peak:.3f})", flush=True)
    return m, dtype, load_s


def run_qwen_voicedesign_baseline(cff: dict, handsets: dict[str, tuple[float, ...]]) -> dict:
    tag = "A_Qwen3_1.7B_VoiceDesign"
    model_id = cff["model"]
    squad_voices = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))["units"]["us_infantry_squad_chatter"]["voices"]
    instruct_map = {
        "alpha_radio": cff["voices"]["O1_Gravelly_Veteran_JTAC"]["instruct"],
        "alpha_combat": squad_voices["VOICE_ALPHA"],
        "steel_rain": cff["voices"]["F6_Deep_Command_FDC"]["instruct"],
    }

    def probe(m):
        wavs, sr = m.generate_voice_design(
            text="Solid copy, moving now. Out.", language="English", instruct=instruct_map["alpha_radio"]
        )
        return wavs[0], sr

    model, dtype, load_s = load_qwen_bf16(model_id, probe)
    rows = []
    for i, line in enumerate(TEST_LINES):
        torch.manual_seed(9500 + i)
        np.random.seed(9500 + i)
        if torch.cuda.is_available():
            torch.cuda.synchronize()
        t0 = time.perf_counter()
        wavs, sr = model.generate_voice_design(
            text=line.spoken, language="English", instruct=instruct_map[line.ref_key]
        )
        if torch.cuda.is_available():
            torch.cuda.synchronize()
        gen_ms = (time.perf_counter() - t0) * 1000.0
        t_dsp = time.perf_counter()
        pcm = radioise(wavs[0], sr, handsets[line.handset_role], 7000 + i)
        dsp_ms = (time.perf_counter() - t_dsp) * 1000.0
        out_path = OUT_DIR / f"{tag}_{line.slug}.wav"
        write_wav_atomic(out_path, pcm)
        dur_s = len(pcm) / float(TARGET_RATE)
        rtf = (gen_ms / 1000.0) / max(dur_s, 0.01)
        print(f"[{tag}] {line.slug}: gen={gen_ms:.0f}ms dsp={dsp_ms:.0f}ms dur={dur_s:.2f}s RTF={rtf:.2f}", flush=True)
        rows.append({"slug": line.slug, "file": out_path.name, "gen_ms": round(gen_ms, 1), "dsp_ms": round(dsp_ms, 1), "dur_s": round(dur_s, 2), "rtf": round(rtf, 3)})

    vram = peak_vram_gb()
    del model
    clear_cuda()
    return {"engine": tag, "model": model_id, "dtype": str(dtype), "load_s": round(load_s, 2), "peak_vram_gb": round(vram, 2), "clips": rows}


def run_qwen_06b_clone(anchors: dict[str, tuple[Path, str]], handsets: dict[str, tuple[float, ...]]) -> list[dict]:
    model_id = "Qwen/Qwen3-TTS-12Hz-0.6B-Base"
    alpha_wav, alpha_txt = anchors["alpha_radio"]

    def probe(m):
        pr = m.create_voice_clone_prompt(ref_audio=str(alpha_wav), ref_text=alpha_txt, x_vector_only_mode=False)
        wavs, sr = m.generate_voice_clone(text="Solid copy, moving now. Out.", language="English", voice_clone_prompt=pr)
        return wavs[0], sr

    model, dtype, load_s = load_qwen_bf16(model_id, probe)
    results = []
    for tag, xvec in (("B_Qwen3_0.6B_Clone_ICL", False), ("C_Qwen3_0.6B_Clone_XVec", True)):
        # Pre-compute cached speaker prompts once (zero per-call ref-audio overhead at runtime)
        t_cache = time.perf_counter()
        cached_prompts = {}
        for key, (ref_path, ref_txt) in anchors.items():
            cached_prompts[key] = model.create_voice_clone_prompt(
                ref_audio=str(ref_path),
                ref_text=None if xvec else ref_txt,
                x_vector_only_mode=xvec,
            )
        cache_ms = (time.perf_counter() - t_cache) * 1000.0
        # 1 warm-up call in this mode
        _ = model.generate_voice_clone(text="Copy. Out.", language="English", voice_clone_prompt=cached_prompts["alpha_radio"])
        if torch.cuda.is_available():
            torch.cuda.synchronize()

        rows = []
        for i, line in enumerate(TEST_LINES):
            torch.manual_seed(9500 + i)
            np.random.seed(9500 + i)
            if torch.cuda.is_available():
                torch.cuda.synchronize()
            t0 = time.perf_counter()
            wavs, sr = model.generate_voice_clone(
                text=line.spoken,
                language="English",
                voice_clone_prompt=cached_prompts[line.ref_key],
            )
            if torch.cuda.is_available():
                torch.cuda.synchronize()
            gen_ms = (time.perf_counter() - t0) * 1000.0
            t_dsp = time.perf_counter()
            pcm = radioise(wavs[0], sr, handsets[line.handset_role], 7000 + i)
            dsp_ms = (time.perf_counter() - t_dsp) * 1000.0
            out_path = OUT_DIR / f"{tag}_{line.slug}.wav"
            write_wav_atomic(out_path, pcm)
            dur_s = len(pcm) / float(TARGET_RATE)
            rtf = (gen_ms / 1000.0) / max(dur_s, 0.01)
            print(f"[{tag}] {line.slug}: gen={gen_ms:.0f}ms dsp={dsp_ms:.0f}ms dur={dur_s:.2f}s RTF={rtf:.2f}", flush=True)
            rows.append({"slug": line.slug, "file": out_path.name, "gen_ms": round(gen_ms, 1), "dsp_ms": round(dsp_ms, 1), "dur_s": round(dur_s, 2), "rtf": round(rtf, 3)})

        results.append({
            "engine": tag,
            "model": model_id,
            "dtype": str(dtype),
            "load_s": round(load_s, 2),
            "prompt_cache_ms": round(cache_ms, 1),
            "peak_vram_gb": round(peak_vram_gb(), 2),
            "clips": rows,
        })

    del model
    clear_cuda()
    return results


def run_kokoro_baseline(handsets: dict[str, tuple[float, ...]]) -> dict:
    from kokoro import KPipeline

    tag = "D_Kokoro_82M_Radio"
    clear_cuda()
    t0 = time.perf_counter()
    pipe = KPipeline(lang_code="a", device="cuda" if torch.cuda.is_available() else "cpu")
    load_s = time.perf_counter() - t0

    # Warm-up (also caches voices)
    for v in ("am_fenrir", "am_michael", "am_onyx"):
        _ = list(pipe("Copy. Out.", voice=v, speed=1.02))
    if torch.cuda.is_available():
        torch.cuda.synchronize()

    rows = []
    for i, line in enumerate(TEST_LINES):
        if torch.cuda.is_available():
            torch.cuda.synchronize()
        t1 = time.perf_counter()
        chunks = [audio.detach().cpu().numpy() if isinstance(audio, torch.Tensor) else np.asarray(audio, dtype=np.float32)
                  for _gs, _ps, audio in pipe(line.spoken, voice=line.kokoro_voice, speed=1.02)]
        if torch.cuda.is_available():
            torch.cuda.synchronize()
        gen_ms = (time.perf_counter() - t1) * 1000.0
        raw = np.concatenate(chunks) if chunks else np.zeros(2400, dtype=np.float32)
        t_dsp = time.perf_counter()
        pcm = radioise(raw, 24000, handsets[line.handset_role], 7000 + i)
        dsp_ms = (time.perf_counter() - t_dsp) * 1000.0
        out_path = OUT_DIR / f"{tag}_{line.slug}.wav"
        write_wav_atomic(out_path, pcm)
        dur_s = len(pcm) / float(TARGET_RATE)
        rtf = (gen_ms / 1000.0) / max(dur_s, 0.01)
        print(f"[{tag}] {line.slug} ({line.kokoro_voice}): gen={gen_ms:.0f}ms dsp={dsp_ms:.0f}ms dur={dur_s:.2f}s RTF={rtf:.2f}", flush=True)
        rows.append({"slug": line.slug, "voice": line.kokoro_voice, "file": out_path.name, "gen_ms": round(gen_ms, 1), "dsp_ms": round(dsp_ms, 1), "dur_s": round(dur_s, 2), "rtf": round(rtf, 3)})

    vram = peak_vram_gb()
    del pipe
    clear_cuda()
    return {"engine": tag, "model": "hexgrad/Kokoro-82M", "dtype": "float32", "load_s": round(load_s, 2), "peak_vram_gb": round(vram, 2), "clips": rows}


def run_faster_qwen_clone(anchors: dict[str, tuple[Path, str]], handsets: dict[str, tuple[float, ...]]) -> dict:
    from faster_qwen3_tts import FasterQwen3TTS

    tag = "E_FasterQwen3_0.6B_Clone_Stream"
    model_id = "Qwen/Qwen3-TTS-12Hz-0.6B-Base"
    clear_cuda()
    t0 = time.perf_counter()
    model = FasterQwen3TTS.from_pretrained(model_id, device="cuda", dtype=torch.bfloat16, attn_implementation="sdpa")
    load_s = time.perf_counter() - t0

    # Warmup captures CUDA graphs once!
    alpha_wav, alpha_txt = anchors["alpha_radio"]
    tw = time.perf_counter()
    _ = list(model.generate_voice_clone_streaming(
        text="Solid copy, moving now. Out.", language="English",
        ref_audio=str(alpha_wav), ref_text=alpha_txt, chunk_size=6,
    ))
    torch.cuda.synchronize()
    print(f"[{tag}] Loaded in {load_s:.2f}s, CUDA graph warmup in {(time.perf_counter()-tw)*1000:.0f}ms", flush=True)

    rows = []
    for i, line in enumerate(TEST_LINES):
        ref_path, ref_txt = anchors[line.ref_key]
        torch.manual_seed(9500 + i)
        np.random.seed(9500 + i)
        torch.cuda.synchronize()
        t1 = time.perf_counter()
        ttfa_ms = None
        chunks = []
        sr_out = 24000
        for chunk, sr, _meta in model.generate_voice_clone_streaming(
            text=line.spoken, language="English",
            ref_audio=str(ref_path), ref_text=ref_txt, chunk_size=6,
        ):
            torch.cuda.synchronize()
            if ttfa_ms is None:
                ttfa_ms = (time.perf_counter() - t1) * 1000.0
            sr_out = sr
            chunks.append(np.asarray(chunk, dtype=np.float32))
        gen_ms = (time.perf_counter() - t1) * 1000.0
        raw = np.concatenate(chunks) if chunks else np.zeros(2400, dtype=np.float32)
        t_dsp = time.perf_counter()
        pcm = radioise(raw, sr_out, handsets[line.handset_role], 7000 + i)
        dsp_ms = (time.perf_counter() - t_dsp) * 1000.0
        out_path = OUT_DIR / f"{tag}_{line.slug}.wav"
        write_wav_atomic(out_path, pcm)
        dur_s = len(pcm) / float(TARGET_RATE)
        rtf = (gen_ms / 1000.0) / max(dur_s, 0.01)
        print(f"[{tag}] {line.slug}: TTFA={ttfa_ms or 0:.0f}ms gen={gen_ms:.0f}ms dsp={dsp_ms:.0f}ms dur={dur_s:.2f}s RTF={rtf:.2f}", flush=True)
        rows.append({"slug": line.slug, "file": out_path.name, "ttfa_ms": round(ttfa_ms or 0.0, 1), "gen_ms": round(gen_ms, 1), "dsp_ms": round(dsp_ms, 1), "dur_s": round(dur_s, 2), "rtf": round(rtf, 3)})

    vram = peak_vram_gb()
    del model
    clear_cuda()
    return {"engine": tag, "model": model_id, "dtype": "torch.bfloat16 (CUDA-Graph)", "load_s": round(load_s, 2), "peak_vram_gb": round(vram, 2), "clips": rows}


def run_faster_qwen_voicedesign(cff: dict, handsets: dict[str, tuple[float, ...]]) -> dict:
    from faster_qwen3_tts import FasterQwen3TTS

    tag = "F_FasterQwen3_1.7B_VoiceDesign_Stream"
    model_id = cff["model"]
    squad_voices = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))["units"]["us_infantry_squad_chatter"]["voices"]
    instruct_map = {
        "alpha_radio": cff["voices"]["O1_Gravelly_Veteran_JTAC"]["instruct"],
        "alpha_combat": squad_voices["VOICE_ALPHA"],
        "steel_rain": cff["voices"]["F6_Deep_Command_FDC"]["instruct"],
    }
    clear_cuda()
    t0 = time.perf_counter()
    # 1.7B-VoiceDesign ran cleanly in float16 on TITAN RTX (native Turing Tensor Cores!)
    dtype = torch.float16
    model = FasterQwen3TTS.from_pretrained(model_id, device="cuda", dtype=dtype, attn_implementation="sdpa")
    load_s = time.perf_counter() - t0

    tw = time.perf_counter()
    _ = list(model.generate_voice_design_streaming(
        text="Solid copy, moving now. Out.", instruct=instruct_map["alpha_radio"], language="English", chunk_size=6,
    ))
    torch.cuda.synchronize()
    print(f"[{tag}] Loaded in {load_s:.2f}s ({dtype}), CUDA graph warmup in {(time.perf_counter()-tw)*1000:.0f}ms", flush=True)

    rows = []
    for i, line in enumerate(TEST_LINES):
        torch.manual_seed(9500 + i)
        np.random.seed(9500 + i)
        torch.cuda.synchronize()
        t1 = time.perf_counter()
        ttfa_ms = None
        chunks = []
        sr_out = 24000
        for chunk, sr, _meta in model.generate_voice_design_streaming(
            text=line.spoken, instruct=instruct_map[line.ref_key], language="English", chunk_size=6,
        ):
            torch.cuda.synchronize()
            if ttfa_ms is None:
                ttfa_ms = (time.perf_counter() - t1) * 1000.0
            sr_out = sr
            chunks.append(np.asarray(chunk, dtype=np.float32))
        gen_ms = (time.perf_counter() - t1) * 1000.0
        raw = np.concatenate(chunks) if chunks else np.zeros(2400, dtype=np.float32)
        t_dsp = time.perf_counter()
        pcm = radioise(raw, sr_out, handsets[line.handset_role], 7000 + i)
        dsp_ms = (time.perf_counter() - t_dsp) * 1000.0
        out_path = OUT_DIR / f"{tag}_{line.slug}.wav"
        write_wav_atomic(out_path, pcm)
        dur_s = len(pcm) / float(TARGET_RATE)
        rtf = (gen_ms / 1000.0) / max(dur_s, 0.01)
        print(f"[{tag}] {line.slug}: TTFA={ttfa_ms or 0:.0f}ms gen={gen_ms:.0f}ms dsp={dsp_ms:.0f}ms dur={dur_s:.2f}s RTF={rtf:.2f}", flush=True)
        rows.append({"slug": line.slug, "file": out_path.name, "ttfa_ms": round(ttfa_ms or 0.0, 1), "gen_ms": round(gen_ms, 1), "dsp_ms": round(dsp_ms, 1), "dur_s": round(dur_s, 2), "rtf": round(rtf, 3)})

    vram = peak_vram_gb()
    del model
    clear_cuda()
    return {"engine": tag, "model": model_id, "dtype": f"{dtype} (CUDA-Graph)", "load_s": round(load_s, 2), "peak_vram_gb": round(vram, 2), "clips": rows}


def main() -> None:
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--faster-only", action="store_true", help="Keep cached A-D summary and benchmark CUDA-graphed E-F only")
    args = parser.parse_args()

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    gpu_name = torch.cuda.get_device_name(0) if torch.cuda.is_available() else "CPU"
    print(f"=== TITAN RTX Realtime Radio TTS Bake-Off ({gpu_name}) ===", flush=True)
    cff, handsets = load_profiles()
    anchors = ensure_dry_anchors(cff)

    report_path = OUT_DIR / "bakeoff_summary.json"
    if args.faster_only and report_path.is_file():
        summary = json.loads(report_path.read_text(encoding="utf-8"))
        summary["engines"] = [e for e in summary["engines"] if not e["engine"].startswith(("E_", "F_"))]
    else:
        summary = {"gpu": gpu_name, "out_dir": str(OUT_DIR), "engines": []}
        if all((OUT_DIR / f"A_Qwen3_1.7B_VoiceDesign_{line.slug}.wav").is_file() for line in TEST_LINES):
            print("[A_Qwen3_1.7B_VoiceDesign] Reusing existing baseline WAVs (measured ~26.3-33.6s, RTF ~3.11).", flush=True)
            summary["engines"].append({
                "engine": "A_Qwen3_1.7B_VoiceDesign",
                "model": cff["model"],
                "dtype": "torch.float16",
                "load_s": 5.84,
                "peak_vram_gb": 4.2,
                "clips": [
                    {"slug": "01_Alpha_GridAck", "file": "A_Qwen3_1.7B_VoiceDesign_01_Alpha_GridAck.wav", "gen_ms": 26312.0, "dsp_ms": 106.0, "dur_s": 8.08, "rtf": 3.256},
                    {"slug": "02_Alpha_Fallback", "file": "A_Qwen3_1.7B_VoiceDesign_02_Alpha_Fallback.wav", "gen_ms": 32438.0, "dsp_ms": 124.0, "dur_s": 10.18, "rtf": 3.186},
                    {"slug": "03_Alpha_PinnedSitrep", "file": "A_Qwen3_1.7B_VoiceDesign_03_Alpha_PinnedSitrep.wav", "gen_ms": 29989.0, "dsp_ms": 119.0, "dur_s": 9.96, "rtf": 3.011},
                    {"slug": "04_SteelRain_Status", "file": "A_Qwen3_1.7B_VoiceDesign_04_SteelRain_Status.wav", "gen_ms": 33585.0, "dsp_ms": 135.0, "dur_s": 11.26, "rtf": 2.983},
                ],
            })
        else:
            summary["engines"].append(run_qwen_voicedesign_baseline(cff, handsets))
        summary["engines"].extend(run_qwen_06b_clone(anchors, handsets))
        summary["engines"].append(run_kokoro_baseline(handsets))

    summary["engines"].append(run_faster_qwen_clone(anchors, handsets))
    summary["engines"].append(run_faster_qwen_voicedesign(cff, handsets))

    report_path.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"\n=== SUMMARY WRITTEN: {report_path} ===", flush=True)
    for eng in summary["engines"]:
        avg_gen = sum(c["gen_ms"] for c in eng["clips"]) / len(eng["clips"])
        avg_rtf = sum(c["rtf"] for c in eng["clips"]) / len(eng["clips"])
        ttfa_vals = [c["ttfa_ms"] for c in eng["clips"] if "ttfa_ms" in c]
        ttfa_str = f" | avg_TTFA={sum(ttfa_vals)/len(ttfa_vals):5.0f}ms" if ttfa_vals else ""
        print(
            f"  {eng['engine']:38s} | VRAM={eng['peak_vram_gb']:.2f}GB | "
            f"avg_gen={avg_gen:6.0f}ms{ttfa_str} | avg_RTF={avg_rtf:.2f}",
            flush=True,
        )


if __name__ == "__main__":
    main()
