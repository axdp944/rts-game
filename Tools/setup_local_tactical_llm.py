"""Idempotent local setup for the ModernCombatRTS Tactical Brain (llama.cpp CUDA + Qwen3-4B-Instruct Q4_K_M).

Downloads into gitignored Intermediate/RiverfrontLLM/ (plus standard Hugging Face cache):
  - Official llama.cpp Windows CUDA 12.4 runtime + llama-server.exe
  - unsloth/Qwen3-4B-Instruct-2507-GGUF (Qwen3-4B-Instruct-2507-Q4_K_M.gguf, ~2.5 GB)

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/setup_local_tactical_llm.py
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

from huggingface_hub import hf_hub_download

ROOT = Path(__file__).resolve().parents[1]
LLM_DIR = ROOT / "Intermediate/RiverfrontLLM"
BIN_DIR = LLM_DIR / "llama-bin"
SERVER_EXE = BIN_DIR / "llama-server.exe"

LLAMA_RELEASE_TAG = "b13810"
LLAMA_ZIPS = (
    f"https://github.com/ggml-org/llama.cpp/releases/download/{LLAMA_RELEASE_TAG}/llama-{LLAMA_RELEASE_TAG}-bin-win-cuda-12.4-x64.zip",
    f"https://github.com/ggml-org/llama.cpp/releases/download/{LLAMA_RELEASE_TAG}/cudart-llama-bin-win-cuda-12.4-x64.zip",
)
GGUF_REPO = "unsloth/Qwen3-4B-Instruct-2507-GGUF"
GGUF_FILE = "Qwen3-4B-Instruct-2507-Q4_K_M.gguf"
MANIFEST_PATH = LLM_DIR / "runtime.json"


def download_file(url: str, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_suffix(dst.suffix + ".part")
    print(f"[LLM-SETUP] Downloading {url} ...", flush=True)
    req = urllib.request.Request(url, headers={"User-Agent": "ModernCombatRTS"})
    with urllib.request.urlopen(req, timeout=180) as resp, tmp.open("wb") as out:
        shutil.copyfileobj(resp, out, length=1024 * 1024)
    tmp.replace(dst)


def ensure_llama_server() -> Path:
    if SERVER_EXE.is_file() and (BIN_DIR / "cudart64_12.dll").is_file():
        print(f"[LLM-SETUP] llama-server already ready: {SERVER_EXE}", flush=True)
        return SERVER_EXE
    BIN_DIR.mkdir(parents=True, exist_ok=True)
    for url in LLAMA_ZIPS:
        zip_path = LLM_DIR / Path(url).name
        if not zip_path.is_file():
            download_file(url, zip_path)
        print(f"[LLM-SETUP] Extracting {zip_path.name} ...", flush=True)
        with zipfile.ZipFile(zip_path, "r") as zf:
            for member in zf.infolist():
                if member.is_dir():
                    continue
                target = BIN_DIR / Path(member.filename).name
                with zf.open(member) as src, target.open("wb") as dst:
                    shutil.copyfileobj(src, dst)
        zip_path.unlink(missing_ok=True)
    if not SERVER_EXE.is_file():
        raise FileNotFoundError(f"Expected llama-server.exe at {SERVER_EXE} after extraction")
    return SERVER_EXE


def ensure_gguf() -> Path:
    print(f"[LLM-SETUP] Ensuring {GGUF_REPO}/{GGUF_FILE} ...", flush=True)
    local_path = Path(hf_hub_download(repo_id=GGUF_REPO, filename=GGUF_FILE))
    print(f"[LLM-SETUP] GGUF ready: {local_path} ({local_path.stat().st_size / 1e9:.2f} GB)", flush=True)
    return local_path


def main() -> None:
    LLM_DIR.mkdir(parents=True, exist_ok=True)
    exe = ensure_llama_server()
    gguf = ensure_gguf()
    res = subprocess.run([str(exe), "--version"], capture_output=True, text=True, timeout=15)
    ver_line = (res.stdout.strip() or res.stderr.strip()).splitlines()[-1] if (res.stdout or res.stderr) else "unknown"
    manifest = {
        "llama_release": LLAMA_RELEASE_TAG,
        "server_exe": str(exe),
        "gguf_repo": GGUF_REPO,
        "gguf_file": GGUF_FILE,
        "gguf_path": str(gguf),
        "version": ver_line,
    }
    MANIFEST_PATH.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"[LLM-SETUP] COMPLETE: {ver_line}", flush=True)
    print(f"[LLM-SETUP] Manifest: {MANIFEST_PATH}", flush=True)


if __name__ == "__main__":
    main()
