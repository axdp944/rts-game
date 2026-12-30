"""Unified local Tactical Brain (Qwen3-4B-Instruct via llama.cpp) for ModernCombatRTS.

Single local LLM serving three tightly coupled jobs over live UE5 BattlefieldState JSON:
  1. Natural & multi-unit commander voice orders + SitRep questions ("Alpha 1, sitrep?").
  2. Grounded, in-character radio readbacks when UE5 executes or refuses orders.
  3. Event-driven Squad Cortex autonomy (Mission Command [F9] Initiative vs Strict Orders).

Every emitted grid coordinate and action is deterministically sanitized before UE5 executes it.
Falls back seamlessly to fast deterministic templates if llama-server is disabled or unavailable.
"""

from __future__ import annotations

import atexit
import json
import re
import subprocess
import time
import urllib.error
import urllib.request
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

TOOLS_DIR = Path(__file__).resolve().parent
ROOT = TOOLS_DIR.parent
MANIFEST_PATH = ROOT / "Intermediate/RiverfrontLLM/runtime.json"

LLM_PORT = 17773
LLM_BASE_URL = f"http://127.0.0.1:{LLM_PORT}"

VALID_ACTIONS = frozenset({
    "move", "take_and_hold", "assault", "bound", "stealth_move", "withdraw",
    "suppress", "smoke", "halt", "hold_position", "posture",
    "mortar_area", "mortar_targeted", "mortar_deploy", "mortar_undeploy",
})
VALID_FEATURES = frozenset({
    "", "treeline", "house", "wall", "rock", "brush", "high_ground", "foxhole", "road", "cover",
})
VALID_POSTURES = frozenset({"", "defensive", "tactical", "aggressive", "stealth"})

SITREP_QUERY_RE = re.compile(
    r"\b(sitrep|status|report|how\s+many|ammo|rounds|casualt|wounded|can\s+you|what\s+do\s+you\s+see|"
    r"eyes\s+on|where\s+are\s+you|are\s+you\s+ok|check\s+in|talk\s+to\s+me|situation|who\s+is\s+shooting)\b",
    re.IGNORECASE,
)
COMPOUND_ORDER_RE = re.compile(
    r"\b(while|meanwhile|and\s+(?:have\s+)?(?:alpha|bravo|charlie|longbow|sniper|mortar|steel\s+rain|rover|jackal|chalk))\b",
    re.IGNORECASE,
)

TACTICAL_RESPONSE_SCHEMA: dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "required": ["orders", "reply_unit", "radio_reply", "urgent"],
    "properties": {
        "orders": {
            "type": "array",
            "maxItems": 3,
            "items": {
                "type": "object",
                "additionalProperties": False,
                "required": ["callsign", "action", "grid", "feature", "posture"],
                "properties": {
                    "callsign": {"type": "string"},
                    "action": {"type": "string", "enum": sorted(VALID_ACTIONS)},
                    "grid": {"type": "string"},
                    "feature": {"type": "string", "enum": sorted(VALID_FEATURES)},
                    "posture": {"type": "string", "enum": sorted(VALID_POSTURES)},
                },
            },
        },
        "reply_unit": {"type": "string"},
        "radio_reply": {"type": "string"},
        "urgent": {"type": "boolean"},
    },
}

READBACK_SCHEMA: dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "required": ["radio_reply", "urgent"],
    "properties": {
        "radio_reply": {"type": "string"},
        "urgent": {"type": "boolean"},
    },
}

SYSTEM_PROMPT = (
    "You are the tactical radio AI for ModernCombatRTS (modern US Army/USMC RTS). "
    "Return compact JSON with keys: orders (list of {callsign, action, grid, feature, posture}), reply_unit, radio_reply, urgent.\n"
    "Valid action values: move, take_and_hold, assault, bound, stealth_move, withdraw, suppress, smoke, halt, hold_position, posture, mortar_area, mortar_targeted, mortar_deploy, mortar_undeploy.\n"
    "Valid feature values: '', treeline, house, wall, rock, brush, high_ground, foxhole, road, cover. "
    "Valid posture values: '', defensive, tactical, aggressive, stealth.\n"
    "Example multi-unit output: {\"orders\":[{\"callsign\":\"ALPHA 1\",\"action\":\"suppress\",\"grid\":\"15 12\",\"feature\":\"treeline\",\"posture\":\"\"},"
    "{\"callsign\":\"BRAVO 1\",\"action\":\"bound\",\"grid\":\"15 11\",\"feature\":\"\",\"posture\":\"tactical\"}],"
    "\"reply_unit\":\"ALPHA 1\",\"radio_reply\":\"Actual, Alpha 1 suppressing treeline 15 12 while Bravo 1 bounds to 15 11. Out.\",\"urgent\":true}\n"
    "RULES:\n"
    "- Read friendly_squads and spotted_hostiles carefully: pinned/suppressed/wia belong ONLY to that friendly squad, NEVER to enemies.\n"
    "- NEVER invent enemies outside spotted_hostiles (Fog of War) or grids outside grid_bounds. Grid format: '14 12' (4-digit) or '143 128' (6-digit).\n"
    "- When the commander orders units to act, ALWAYS include every ordered unit action in orders[] (never leave orders=[] if orders were given!).\n"
    "- Keep radio_reply to ONE crisp US military radio sentence (<=20 words), addressing 'Actual', ending with 'Over.' or 'Out.'."
)


@dataclass(slots=True)
class BrainDecision:
    orders: list[dict[str, str]] = field(default_factory=list)
    reply_unit: str = "ALPHA 1"
    radio_reply: str = ""
    urgent: bool = False
    used_llm: bool = False
    latency_ms: float = 0.0


def normalize_grid(raw: str) -> str:
    digits = re.sub(r"\D+", "", raw or "")
    if len(digits) == 4:
        return f"{digits[:2]} {digits[2:]}"
    if len(digits) == 6:
        return f"{digits[:3]} {digits[3:]}"
    return ""


def sanitize_orders(raw_orders: Any, state: dict[str, Any], max_orders: int = 3) -> list[dict[str, str]]:
    """Deterministic trust boundary: validate every action, callsign, grid, feature, and posture."""
    if not isinstance(raw_orders, list):
        return []
    known_allies = {str(u.get("callsign", "")).upper(): str(u.get("callsign", "")) for u in state.get("allies", [])}
    grid_min = state.get("grid_min", [10, 10])
    grid_max = state.get("grid_max", [25, 25])
    clean: list[dict[str, str]] = []
    for item in raw_orders:
        if len(clean) >= max_orders:
            break
        if not isinstance(item, dict):
            continue
        action = str(item.get("action", "")).strip().lower()
        if action not in VALID_ACTIONS:
            continue
        callsign = str(item.get("callsign", "")).strip()
        up = callsign.upper()
        if up in known_allies:
            callsign = known_allies[up]
        grid = normalize_grid(str(item.get("grid", "")))
        if grid:
            parts = grid.split()
            e2 = int(parts[0][:2])
            n2 = int(parts[1][:2])
            if not (int(grid_min[0]) <= e2 <= int(grid_max[0]) and int(grid_min[1]) <= n2 <= int(grid_max[1])):
                continue  # Reject out-of-bounds LLM grid hallucination cleanly!
        needs_grid = action in {
            "move", "take_and_hold", "assault", "bound", "stealth_move", "withdraw",
            "suppress", "smoke", "mortar_area", "mortar_targeted",
        }
        if needs_grid and not grid:
            continue
        feature = str(item.get("feature", "")).strip().lower()
        if feature not in VALID_FEATURES:
            feature = ""
        posture = str(item.get("posture", "")).strip().lower()
        if posture not in VALID_POSTURES:
            posture = ""
        clean.append({
            "callsign": callsign,
            "action": action,
            "grid": grid,
            "feature": feature,
            "posture": posture,
        })
    return clean


def compact_state_for_prompt(state: dict[str, Any]) -> dict[str, Any]:
    """Keep prompt compact (~250-450 tokens) for sub-500ms prefill + decode on TITAN RTX."""
    allies = []
    for u in state.get("allies", [])[:12]:
        allies.append({
            "id": u.get("callsign", ""),
            "type": u.get("type", ""),
            "grid": u.get("grid4", ""),
            "grid6": u.get("grid6", ""),
            "hp": u.get("hp_pct", 100),
            "wia": u.get("wia", 0),
            "ammo": u.get("ammo_pct", 100),
            "posture": u.get("posture", ""),
            "cover": u.get("in_cover", False),
            "suppressed": u.get("suppressed", False),
            "pinned": u.get("pinned", False),
            "combat": u.get("in_combat", False),
            "mortar": u.get("mortar_state", ""),
        })
    enemies = []
    for e in state.get("enemies", [])[:10]:
        enemies.append({
            "id": e.get("callsign", ""),
            "type": e.get("type", ""),
            "grid": e.get("grid4", ""),
            "hp": e.get("hp_pct", 100),
            "cover": e.get("in_cover", False),
        })
    gmin = state.get("grid_min", [10, 10])
    gmax = state.get("grid_max", [19, 18])
    return {
        "map": state.get("map", "NaturalValley"),
        "autonomy": state.get("autonomy_mode", "initiative"),
        "selected": state.get("selected", ""),
        "grid_bounds": f"{gmin[0]:02d} {gmin[1]:02d} to {gmax[0]:02d} {gmax[1]:02d}",
        "friendly_squads": allies,
        "spotted_hostiles": enemies,
    }


def pick_ack_bank_intent(event: dict[str, Any], state: dict[str, Any]) -> tuple[str, str, bool]:
    """Map routine UE5 order_result events to an instant pre-baked locked Qwen3-1.7B ack intent.

    Returns (unit, intent_key, urgent). Returns intent_key='' whenever the situation needs
    dynamic live synthesis (landmark fallbacks like 'NO HOUSE -> ...', specific refusals, etc.).
    """
    unit = str(event.get("unit") or state.get("selected") or "ALPHA 1").strip()
    ok = bool(event.get("ok", True))
    spot = str(event.get("spot", "")).strip().upper()
    intent = str(event.get("intent", "MOVE")).upper()
    reason = str(event.get("reason", "")).strip().lower()

    ally_info = next((u for u in state.get("allies", []) if str(u.get("callsign", "")).upper() == unit.upper()), {})
    urgent = bool(ally_info.get("pinned") or ally_info.get("suppressed") or int(ally_info.get("wia", 0)) > 0)

    if not ok:
        # Specific refusals (deployed mortar, out of bounds, pinned, blocked route) stay dynamic!
        if any(k in reason for k in ("undeploy", "deployed", "outside", "invalid", "pinned", "route")):
            return unit, "", urgent
        return unit, "say_again", False

    # Landmark fallback ("NO HOUSE -> OPT: TREELINE") deserves dynamic explanation!
    if spot.startswith("NO ") and "->" in spot:
        return unit, "", urgent

    if "MORTAR" in intent or "STEEL RAIN" in unit.upper():
        if "UNDEPLOYING" in intent:
            return "STEEL RAIN", "mortar_undeploy", False
        if "DEPLOYING" in intent:
            return "STEEL RAIN", "mortar_deploy", False
        return "STEEL RAIN", "move_calm", False

    if "HALT" in intent or "HOLD" in intent:
        return unit, "hold", urgent
    if "POSTURE" in intent:
        return unit, "posture", urgent
    if "SUPPRESS" in intent:
        return unit, "suppress", True
    if "SMOKE" in intent:
        return unit, "smoke", True
    if "TAKE & HOLD" in intent:
        return unit, "take_and_hold", urgent
    if "ASSAULT" in intent:
        return unit, "assault", True
    if "BOUND" in intent:
        return unit, "bound", urgent
    if "STEALTH" in intent:
        return unit, "stealth", False
    if "FALL BACK" in intent or "WITHDRAW" in intent:
        return unit, "withdraw", True

    if not urgent:
        if "TREELINE" in spot or "WOOD" in spot:
            return unit, "move_treeline", False
        if "HOUSE" in spot:
            return unit, "move_house", False
        if "WALL" in spot or "SANDBAG" in spot:
            return unit, "move_wall", False
        if "HIGH GROUND" in spot:
            return unit, "move_high_ground", False
        return unit, "move_calm", False
    return unit, "move_urgent", True


def deterministic_readback(event: dict[str, Any], state: dict[str, Any]) -> tuple[str, str, bool]:
    """Instant, zero-hallucination military radio readback template when LLM is off or for fast routine acks."""
    unit = str(event.get("unit") or state.get("selected") or "ALPHA 1").strip()
    ok = bool(event.get("ok", True))
    grid = str(event.get("grid", "")).replace("AB ", "").strip()
    spot = str(event.get("spot", "")).strip()
    intent = str(event.get("intent", "MOVE")).upper()
    reason = str(event.get("reason", "")).strip()

    ally_info = next((u for u in state.get("allies", []) if str(u.get("callsign", "")).upper() == unit.upper()), {})
    urgent = bool(ally_info.get("pinned") or ally_info.get("suppressed") or int(ally_info.get("wia", 0)) > 0)

    if not ok:
        low_reason = reason.lower()
        if "undeploy" in low_reason or "deployed" in low_reason:
            return unit, f"Actual, {unit}, negative movement, tubes still deployed, say undeploy first. Over.", False
        if "outside" in low_reason or "invalid" in low_reason:
            return unit, f"Actual, {unit}, say again, grid {grid or 'unknown'} is outside our sector. Over.", False
        if "pinned" in low_reason:
            return unit, f"Actual, {unit}, negative advance, we are pinned down and need covering fire. Over.", True
        if "route" in low_reason:
            return unit, f"Actual, {unit}, negative route to grid {grid}, terrain is blocked. Over.", urgent
        return unit, f"Actual, {unit}, say again last transmission. Over.", False

    if "MORTAR" in intent or "STEEL RAIN" in unit.upper():
        if "DEPLOYING" in intent:
            return "STEEL RAIN", "Actual, Steel Rain, solid copy, setting up tubes now, twenty seconds to hot. Out.", False
        if "UNDEPLOYING" in intent:
            return "STEEL RAIN", "Actual, Steel Rain, copy packing up tubes for transport, twenty seconds. Out.", False
        return "STEEL RAIN", f"Actual, Steel Rain, shot mission copied on grid {grid}, laying tubes now. Out.", False

    if "HALT" in intent or "HOLD" in intent:
        return unit, f"{unit}, copy, holding position. Out.", urgent
    if "POSTURE" in intent:
        return unit, f"{unit}, copy, shifting posture. Out.", urgent
    if "SUPPRESS" in intent:
        return unit, f"{unit}, suppressing {grid}. Out.", True
    if "SMOKE" in intent:
        return unit, f"{unit}, smoke out on {grid}. Out.", urgent

    # Handle landmark fallback explicitly (e.g. "NO HOUSE -> OPT: TREELINE")
    if spot.upper().startswith("NO ") and "->" in spot:
        missing, chosen = [s.strip().lower() for s in spot.split("->", 1)]
        missing = missing.replace("no ", "")
        chosen = chosen.replace("opt:", "").strip()
        return (
            unit,
            f"{unit}, negative {missing} in {grid}, taking {chosen}. Out.",
            urgent,
        )

    spot_phrase = ""
    s_up = spot.upper()
    if "TREELINE" in s_up or "WOOD" in s_up:
        spot_phrase = " treeline"
    elif "HOUSE" in s_up:
        spot_phrase = " compound"
    elif "WALL" in s_up or "SANDBAG" in s_up:
        spot_phrase = " wall"
    elif "HIGH GROUND" in s_up:
        spot_phrase = " ridge"
    elif "ROCK" in s_up or "BOULDER" in s_up:
        spot_phrase = " rocks"

    if "TAKE & HOLD" in intent:
        return unit, f"{unit}, copy, taking and holding {grid}{spot_phrase}. Out.", urgent
    if "ASSAULT" in intent:
        return unit, f"{unit}, assaulting {grid}{spot_phrase}. Out.", True
    if "BOUND" in intent:
        return unit, f"{unit}, bounding to {grid}{spot_phrase}. Out.", urgent
    if "STEALTH" in intent:
        return unit, f"{unit}, stealth move to {grid}{spot_phrase}. Out.", False
    if "FALL BACK" in intent or "WITHDRAW" in intent:
        return unit, f"{unit}, falling back to {grid}. Out.", True
    return unit, f"{unit}, solid copy {grid}{spot_phrase}, moving. Out.", urgent


def deterministic_sitrep(callsign: str, state: dict[str, Any]) -> tuple[str, str, bool]:
    """Deterministic fallback SitRep when commander asks for status without LLM."""
    allies = state.get("allies", [])
    up = callsign.upper()
    unit = next((u for u in allies if up and up in str(u.get("callsign", "")).upper()), None)
    if not unit and allies:
        sel = str(state.get("selected", "")).upper()
        unit = next((u for u in allies if str(u.get("callsign", "")).upper() == sel), allies[0])
    if not unit:
        return "ALPHA 1", "Actual, all stations green, standing by for orders. Over.", False
    name = str(unit.get("callsign", "ALPHA 1"))
    grid = str(unit.get("grid4", "")).replace("AB ", "")
    wia = int(unit.get("wia", 0))
    ammo = int(unit.get("ammo_pct", 100))
    pinned = bool(unit.get("pinned"))
    suppressed = bool(unit.get("suppressed"))
    enemies = state.get("enemies", [])
    status = "pinned down under heavy fire" if pinned else ("taking fire" if suppressed else "in cover and green")
    wia_part = f", {wia} wounded" if wia > 0 else ""
    enemy_part = f", eyes on {len(enemies)} hostile contact" + ("s" if len(enemies) != 1 else "") if enemies else ", no current contacts"
    return name, f"Actual, {name} at grid {grid}, {status}{wia_part}, ammo {ammo} percent{enemy_part}. Over.", (pinned or suppressed or wia > 0)


class TacticalBrain:
    """Manages local llama-server (Qwen3-4B-Instruct Q4_K_M) + unified tactical reasoning & autonomy."""

    def __init__(self, enable_llm: bool = True, ctx_size: int = 4096) -> None:
        self.enable_llm = enable_llm
        self.ctx_size = ctx_size
        self._proc: subprocess.Popen | None = None
        self._online = False
        self._last_unit_autonomy_at: dict[str, float] = {}
        self._last_global_autonomy_at: float = 0.0
        atexit.register(self.stop)

    @property
    def is_llm_online(self) -> bool:
        return self._online

    def start(self) -> bool:
        if not self.enable_llm:
            print("[BRAIN] Local LLM disabled (--no-llm); using deterministic parser + radio templates.", flush=True)
            return False
        if self._ping_server():
            self._online = True
            print(f"[BRAIN] Connected to existing llama-server on {LLM_BASE_URL}.", flush=True)
            return True
        if not MANIFEST_PATH.is_file():
            print(f"[BRAIN] No local LLM manifest at {MANIFEST_PATH} — run Tools/setup_local_tactical_llm.py.", flush=True)
            return False
        cfg = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
        exe = Path(cfg["server_exe"])
        gguf = Path(cfg["gguf_path"])
        if not exe.is_file() or not gguf.is_file():
            print(f"[BRAIN] Missing llama-server or GGUF ({exe}, {gguf}). Falling back to templates.", flush=True)
            return False

        cmd = [
            str(exe),
            "--model", str(gguf),
            "--host", "127.0.0.1",
            "--port", str(LLM_PORT),
            "--n-gpu-layers", "99",
            "--ctx-size", str(self.ctx_size),
            "--parallel", "1",
            "--fit", "off",
            "--flash-attn", "off",
            "--no-warmup",
        ]
        log_path = MANIFEST_PATH.parent / "llama_server.log"
        print(f"[BRAIN] Launching local Qwen3-4B Tactical Brain ({gguf.name}) on TITAN RTX...", flush=True)
        t0 = time.perf_counter()
        self._log_fp = log_path.open("wb")
        # ABOVE_NORMAL_PRIORITY_CLASS so Windows WDDM doesn't starve CUDA while UE5 renders
        cflags = getattr(subprocess, "ABOVE_NORMAL_PRIORITY_CLASS", 0)
        self._proc = subprocess.Popen(cmd, stdout=self._log_fp, stderr=subprocess.STDOUT, creationflags=cflags)
        deadline = time.perf_counter() + 90.0
        while time.perf_counter() < deadline:
            if self._proc.poll() is not None:
                print(f"[BRAIN] llama-server exited prematurely (code={self._proc.returncode}); see {log_path}.", flush=True)
                self._proc = None
                return False
            if self._ping_server():
                self._online = True
                print(f"[BRAIN] Qwen3-4B Tactical Brain ready in {time.perf_counter() - t0:.2f}s ({LLM_BASE_URL}).", flush=True)
                return True
            time.sleep(0.25)
        print(f"[BRAIN] Timed out waiting for llama-server; see {log_path}. Falling back to templates.", flush=True)
        self.stop()
        return False

    def stop(self) -> None:
        self._online = False
        if self._proc is not None:
            try:
                self._proc.terminate()
                self._proc.wait(timeout=3.0)
            except Exception:
                try:
                    self._proc.kill()
                except Exception:
                    pass
            self._proc = None
        if getattr(self, "_log_fp", None) is not None:
            try:
                self._log_fp.close()
            except Exception:
                pass
            self._log_fp = None

    def _ping_server(self) -> bool:
        try:
            with urllib.request.urlopen(f"{LLM_BASE_URL}/health", timeout=1.0) as r:
                return r.status == 200
        except Exception:
            return False

    def _chat_json(self, user_prompt: str, schema: dict[str, Any], max_tokens: int = 160, temperature: float = 0.25) -> tuple[dict[str, Any] | None, float]:
        if not self._online:
            return None, 0.0
        payload = {
            "model": "qwen3-4b-tactical",
            "temperature": temperature,
            "max_tokens": max_tokens,
            "messages": [
                {"role": "system", "content": SYSTEM_PROMPT},
                {"role": "user", "content": user_prompt},
            ],
            "response_format": {
                "type": "json_schema",
                "json_schema": {"name": "tactical_decision", "strict": True, "schema": schema},
            },
        }
        req = urllib.request.Request(
            f"{LLM_BASE_URL}/v1/chat/completions",
            data=json.dumps(payload).encode("utf-8"),
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        t0 = time.perf_counter()
        try:
            with urllib.request.urlopen(req, timeout=8.0) as resp:
                body = json.loads(resp.read().decode("utf-8"))
            ms = (time.perf_counter() - t0) * 1000.0
            content = body["choices"][0]["message"]["content"]
            return json.loads(content), ms
        except Exception as exc:
            ms = (time.perf_counter() - t0) * 1000.0
            print(f"[BRAIN] LLM call failed ({ms:.0f}ms): {exc}", flush=True)
            return None, ms

    def needs_llm_interpretation(self, transcript: str, deterministic_ok: bool) -> bool:
        if SITREP_QUERY_RE.search(transcript):
            return True
        if COMPOUND_ORDER_RE.search(transcript):
            return True
        return not deterministic_ok

    def interpret_commander_call(self, transcript: str, state: dict[str, Any], fallback_callsign: str = "") -> BrainDecision:
        """Interpret natural/multi-unit orders or SitRep questions using Qwen3-4B grounded in UE5 state."""
        compact = compact_state_for_prompt(state)
        if not self._online:
            if SITREP_QUERY_RE.search(transcript):
                unit, reply, urgent = deterministic_sitrep(fallback_callsign, state)
                return BrainDecision(orders=[], reply_unit=unit, radio_reply=reply, urgent=urgent, used_llm=False)
            return BrainDecision(orders=[], reply_unit=fallback_callsign or "ALPHA 1", radio_reply="", urgent=False, used_llm=False)

        prompt = (
            f"STATE: {json.dumps(compact, separators=(',', ':'))}\n"
            f"COMMANDER RADIO CALL: \"{transcript}\"\n"
            "Interpret the commander's radio call.\n"
            "- If the commander asks for a SitRep/status/advice, set orders=[] and report the addressed friendly squad's EXACT status (hp, wia, pinned, suppressed, spotted_hostiles).\n"
            "- If the commander gives 1 to 3 unit orders (including multi-squad coordination), put EVERY ordered action in orders[].\n"
            "- Set reply_unit to the primary addressed friendly callsign from friendly_squads.\n"
            "- Write ONE crisp military radio_reply from reply_unit to Actual ending with 'Over.' or 'Out.'."
        )
        parsed, ms = self._chat_json(prompt, TACTICAL_RESPONSE_SCHEMA, max_tokens=340, temperature=0.15)
        if not parsed:
            if SITREP_QUERY_RE.search(transcript):
                unit, reply, urgent = deterministic_sitrep(fallback_callsign, state)
                return BrainDecision(orders=[], reply_unit=unit, radio_reply=reply, urgent=urgent, used_llm=False, latency_ms=ms)
            return BrainDecision(latency_ms=ms)

        orders = sanitize_orders(parsed.get("orders"), state)
        reply_unit = str(parsed.get("reply_unit") or fallback_callsign or state.get("selected") or "ALPHA 1").strip()
        radio_reply = str(parsed.get("radio_reply") or "").strip()
        urgent = bool(parsed.get("urgent", False))
        return BrainDecision(orders=orders, reply_unit=reply_unit, radio_reply=radio_reply, urgent=urgent, used_llm=True, latency_ms=ms)

    def craft_order_readback(self, event: dict[str, Any], state: dict[str, Any]) -> BrainDecision:
        """Produce a concise, state-grounded spoken readback right after UE5 executes or refuses a commander order."""
        unit, tmpl_reply, tmpl_urgent = deterministic_readback(event, state)
        spot = str(event.get("spot", ""))
        ok = bool(event.get("ok", True))
        # Use instant deterministic template (~0 ms!) for clean routine acks; invoke Qwen3-4B when there's
        # rich tactical context (landmark fallback, refusal, combat stress/WIA) so readbacks feel genuinely alive!
        needs_nuance = (not ok) or spot.upper().startswith("NO ") or tmpl_urgent
        if not self._online or not needs_nuance:
            return BrainDecision(reply_unit=unit, radio_reply=tmpl_reply, urgent=tmpl_urgent, used_llm=False)

        compact = compact_state_for_prompt(state)
        prompt = (
            f"STATE: {json.dumps(compact, separators=(',', ':'))}\n"
            f"ORDER EXECUTION RESULT: {json.dumps(event, separators=(',', ':'))}\n"
            f"Write ONE crisp military radio reply from {unit} to Actual reporting this exact result "
            "(include the exact grid digits if present, explain any fallback/refusal/suppression/WIA truthfully). "
            "End with 'Out.' if executing or 'Over.' if refused/requesting support."
        )
        parsed, ms = self._chat_json(prompt, READBACK_SCHEMA, max_tokens=64, temperature=0.3)
        if not parsed or not str(parsed.get("radio_reply", "")).strip():
            return BrainDecision(reply_unit=unit, radio_reply=tmpl_reply, urgent=tmpl_urgent, used_llm=False, latency_ms=ms)
        return BrainDecision(
            reply_unit=unit,
            radio_reply=str(parsed["radio_reply"]).strip(),
            urgent=bool(parsed.get("urgent", tmpl_urgent)),
            used_llm=True,
            latency_ms=ms,
        )

    def evaluate_tactical_trigger(self, trigger: dict[str, Any], state: dict[str, Any]) -> BrainDecision | None:
        """Async Squad Cortex (Step 3): responds to battlefield events under [F9] Initiative vs Strict doctrine."""
        now = time.monotonic()
        unit = str(trigger.get("unit") or "ALPHA 1").strip()
        kind = str(trigger.get("trigger") or "").strip().lower()
        if state.get("paused"):
            return None
        # Cooldowns prevent radio spam while keeping reactive battlefield callouts crisp
        if (now - self._last_global_autonomy_at) < 12.0:
            return None
        if (now - self._last_unit_autonomy_at.get(unit.upper(), 0.0)) < 18.0:
            return None

        autonomy_mode = str(state.get("autonomy_mode", "initiative")).lower()
        compact = compact_state_for_prompt(state)

        if not self._online:
            detail = str(trigger.get("detail", "")).strip()
            ally = next((u for u in state.get("allies", []) if str(u.get("callsign", "")).upper() == unit.upper()), {})
            grid = str(ally.get("grid4", "")).replace("AB ", "")
            urgent = kind in {"pinned", "wia", "contact_heavy"}
            if kind == "pinned":
                msg = f"Actual, {unit} in grid {grid}, we are pinned down under heavy fire, need smoke or flank support. Over."
            elif kind == "wia":
                msg = f"Actual, {unit} in grid {grid}, man down, rendering buddy aid and holding perimeter. Over."
            elif kind == "contact_heavy":
                msg = f"Actual, {unit}, spotted {detail or 'heavy hostile'} in sector, requesting guidance. Over."
            elif kind == "arrived_defensive":
                msg = f"Actual, {unit}, on objective grid {grid}, locked in defensive posture. Out."
            else:
                return None
            self._last_global_autonomy_at = now
            self._last_unit_autonomy_at[unit.upper()] = now
            return BrainDecision(orders=[], reply_unit=unit, radio_reply=msg, urgent=urgent, used_llm=False)

        doctrine_rule = (
            "DOCTRINE = STRICT ORDERS: You MUST return orders=[] (do NOT move or spend smoke/ammo autonomously). "
            "Only transmit a brief radio report / request to Actual ending in 'Over.'."
            if autonomy_mode == "strict"
            else
            "DOCTRINE = MISSION COMMAND (INITIATIVE): Act immediately! Populate orders[] with 1 to 2 concrete coordinated orders "
            "when friendly squads can respond (e.g., pinned squad pops smoke on the hostile grid, and an unengaged sister squad suppresses "
            "the hostile grid or bounds to an adjacent flanking grid). Example order: "
            "{\"callsign\":\"BRAVO 1\",\"action\":\"suppress\",\"grid\":\"15 12\",\"feature\":\"\",\"posture\":\"\"}. "
            "Never move a deployed mortar without undeploying. Your radio_reply must report the EXACT action placed in orders[]."
        )
        prompt = (
            f"STATE: {json.dumps(compact, separators=(',', ':'))}\n"
            f"BATTLEFIELD TRIGGER: {json.dumps(trigger, separators=(',', ':'))}\n"
            f"{doctrine_rule}\n"
            f"Speak as {unit} calling Actual on tactical radio (<=20 words)."
        )
        parsed, ms = self._chat_json(prompt, TACTICAL_RESPONSE_SCHEMA, max_tokens=320, temperature=0.2)
        if not parsed:
            return None

        orders = [] if autonomy_mode == "strict" else sanitize_orders(parsed.get("orders"), state, max_orders=2)
        reply_unit = str(parsed.get("reply_unit") or unit).strip()
        radio_reply = str(parsed.get("radio_reply") or "").strip()
        urgent = bool(parsed.get("urgent", kind in {"pinned", "wia", "contact_heavy"}))
        if not radio_reply and not orders:
            return None

        self._last_global_autonomy_at = now
        self._last_unit_autonomy_at[unit.upper()] = now
        return BrainDecision(orders=orders, reply_unit=reply_unit, radio_reply=radio_reply, urgent=urgent, used_llm=True, latency_ms=ms)
