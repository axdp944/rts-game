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
    "mortar_area", "mortar_targeted", "mortar_ffe", "mortar_adjust", "mortar_deploy", "mortar_undeploy",
    "artillery_fire", "artillery_ffe", "artillery_adjust", "artillery_cancel",
})
VALID_FEATURES = frozenset({
    "", "treeline", "house", "wall", "rock", "brush", "high_ground", "foxhole", "road", "cover",
})
VALID_POSTURES = frozenset({"", "defensive", "tactical", "aggressive", "stealth"})

# One greppable table of compact 1-token tactical doctrines expanded deterministically into C++ 0ms micro-autonomy constraints.
DOCTRINE_TABLE: dict[str, dict[str, Any]] = {
    "":               {},
    "hold_strict":    {"leash_m": 0,  "pullback_m": 0,   "allow_flank": False, "allow_ordnance": False, "priority": "any"},
    "fix_suppress":   {"leash_m": 18, "pullback_m": 0,   "allow_flank": False, "allow_ordnance": True,  "priority": "infantry"},
    "flank_free":     {"leash_m": 45, "pullback_m": 0,   "allow_flank": True,  "allow_ordnance": True,  "priority": "any"},
    "assault_push":   {"leash_m": 40, "pullback_m": 0,   "allow_flank": True,  "allow_ordnance": True,  "priority": "any"},
    "overwatch":      {"leash_m": 42, "pullback_m": 120, "allow_flank": True,  "allow_ordnance": True,  "priority": "heavy"},
    "overwatch_hold": {"leash_m": 14, "pullback_m": 125, "allow_flank": False, "allow_ordnance": False, "priority": "sniper"},
    "hq_rear":        {"leash_m": 16, "pullback_m": 125, "allow_flank": False, "allow_ordnance": True,  "priority": "any"},
    "break_contact":  {"leash_m": 35, "pullback_m": 95,  "allow_flank": False, "allow_ordnance": True,  "priority": "any"},
}
VALID_DOCTRINES = frozenset(DOCTRINE_TABLE.keys())


def infer_default_doctrine(action: str, role: str, unit_type: str = "") -> str:
    """Derive safe role-appropriate C++ autonomy constraints when an order leaves doctrine blank."""
    act = (action or "").strip().lower()
    r = (role or "").strip().lower()
    ut = (unit_type or "").strip().lower()
    if act in {"artillery_fire", "artillery_ffe", "artillery_adjust", "artillery_cancel",
               "mortar_area", "mortar_targeted", "mortar_ffe", "mortar_adjust", "mortar_deploy", "mortar_undeploy"}:
        return ""
    if r == "command_hq" or "commander" in ut:
        return "hq_rear"
    if r == "recon_overwatch" or "sniper" in ut:
        return "overwatch_hold" if act in {"hold_position", "stealth_move"} else "overwatch"
    if act == "withdraw":
        return "break_contact"
    if act == "hold_position":
        return "hold_strict"
    if act == "suppress":
        return "fix_suppress"
    if act in {"assault", "bound"}:
        return "assault_push" if act == "assault" else "flank_free"
    if act == "take_and_hold":
        return "flank_free"
    if act == "move" and r == "mobile_escort":
        return "overwatch"
    if act == "move":
        return "flank_free"
    return ""

SITREP_QUERY_RE = re.compile(
    r"\b(sitrep|status|report|how\s+many|ammo|rounds|casualt|wounded|can\s+you|what\s+do\s+you\s+see|"
    r"eyes\s+on|where\s+are\s+you|are\s+you\s+ok|check\s+in|talk\s+to\s+me|situation|who\s+is\s+shooting)\b",
    re.IGNORECASE,
)
COMPOUND_ORDER_RE = re.compile(
    r"\b(while|meanwhile|and\s+(?:have\s+)?(?:alpha|bravo|charlie|longbow|sniper|redleg|red\s+leg|mortar|steel\s+rain|rover|jackal|chalk))\b",
    re.IGNORECASE,
)

TACTICAL_RESPONSE_SCHEMA: dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "required": ["orders", "reply_unit", "radio_reply", "urgent", "mission_summary"],
    "properties": {
        "orders": {
            "type": "array",
            "maxItems": 6,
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
                    "doctrine": {"type": "string", "enum": sorted(VALID_DOCTRINES)},
                },
            },
        },
        "reply_unit": {"type": "string"},
        "radio_reply": {"type": "string"},
        "urgent": {"type": "boolean"},
        "mission_summary": {"type": "string"},
    },
}

def _order_tuple_item_schema(member_callsigns: list[str]) -> dict[str, Any]:
    """6-element positional tuple [callsign, action, grid, feature, posture, doctrine] — fast decode + explicit C++ constraints!"""
    u_prop: dict[str, Any] = {"type": "string", "enum": member_callsigns} if member_callsigns else {"type": "string"}
    return {
        "type": "array",
        "prefixItems": [
            u_prop,
            {"type": "string", "enum": sorted(VALID_ACTIONS)},
            {"type": "string"},
            {"type": "string", "enum": sorted(VALID_FEATURES)},
            {"type": "string", "enum": sorted(VALID_POSTURES)},
            {"type": "string", "enum": sorted(VALID_DOCTRINES)},
        ],
        "minItems": 6,
        "maxItems": 6,
    }


def build_compact_click_schema(
    member_callsigns: list[str],
    min_orders: int | None = None,
    *,
    dynamic_dialogue: bool = False,
) -> dict[str, Any]:
    """Ultra-compact positional-tuple schema constrained strictly to the Task Force's actual member callsigns."""
    count = max(1, min(6, len(member_callsigns)))
    lo = count if min_orders is None else max(1, min(count, min_orders))
    props: dict[str, Any] = {
        "o": {
            "type": "array",
            "minItems": lo,
            "maxItems": count,
            "items": _order_tuple_item_schema(member_callsigns),
        },
    }
    req = ["o"]
    if dynamic_dialogue:
        tu_enum = [c for c in member_callsigns if c.upper() != "STEEL RAIN"] + [""]
        props["tu"] = {"type": "string", "enum": tu_enum}
        props["tx"] = {"type": "string"}
        props["rx"] = {"type": "string"}
        req.extend(["tu", "tx", "rx"])
    return {
        "type": "object",
        "additionalProperties": False,
        "required": req,
        "properties": props,
    }


def _expand_compact_orders(raw: Any) -> list[dict[str, Any]]:
    """Expand 5- or 6-element positional tuples [u,a,g,f,p,d] or compact/canonical dicts into order dicts."""
    if not isinstance(raw, list):
        return []
    out: list[dict[str, Any]] = []
    for item in raw:
        if isinstance(item, (list, tuple)) and len(item) >= 2:
            row: dict[str, Any] = {
                "callsign": item[0] if len(item) > 0 else "",
                "action": item[1] if len(item) > 1 else "",
                "grid": item[2] if len(item) > 2 else "",
                "feature": item[3] if len(item) > 3 else "",
                "posture": item[4] if len(item) > 4 else "",
            }
            if len(item) > 5 and item[5]:
                row["doctrine"] = item[5]
            out.append(row)
        elif isinstance(item, dict):
            row = {
                "callsign": item.get("u", item.get("callsign", "")),
                "action": item.get("a", item.get("action", "")),
                "grid": item.get("g", item.get("grid", "")),
                "feature": item.get("f", item.get("feature", "")),
                "posture": item.get("p", item.get("posture", "")),
            }
            doc_val = item.get("d", item.get("doctrine", ""))
            if doc_val:
                row["doctrine"] = doc_val
            out.append(row)
    return out


def build_compact_tf_trigger_schema(
    member_callsigns: list[str],
    *,
    dynamic_dialogue: bool = False,
) -> dict[str, Any]:
    """Ultra-compact positional-tuple schema for Task Force Commander OODA & reactive triggers."""
    count = max(1, min(6, len(member_callsigns)))
    props: dict[str, Any] = {
        "o": {
            "type": "array",
            "minItems": 0,
            "maxItems": count,
            "items": _order_tuple_item_schema(member_callsigns),
        },
        "r": {"type": "string"},
        "urg": {"type": "boolean"},
    }
    req = ["o", "r", "urg"]
    if dynamic_dialogue:
        tu_enum = [c for c in member_callsigns if c.upper() != "STEEL RAIN"] + [""]
        props["tu"] = {"type": "string", "enum": tu_enum}
        props["tx"] = {"type": "string"}
        props["rx"] = {"type": "string"}
        req.extend(["tu", "tx", "rx"])
    return {
        "type": "object",
        "additionalProperties": False,
        "required": req,
        "properties": props,
    }


DYNAMIC_CONTACT_SCHEMA: dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "required": ["spotter_line", "hq_copy"],
    "properties": {
        "spotter_line": {"type": "string"},
        "hq_copy": {"type": "string"},
    },
}

DYNAMIC_FIELD_REPORT_SCHEMA: dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "required": ["line"],
    "properties": {
        "line": {"type": "string"},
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
    "You are the US Task Force Commander AI for ModernCombatRTS executing the General's intent. Return ONLY single-line minified JSON (NO newlines or indentation) matching the schema.\n"
    "Actions: move, take_and_hold, assault, bound, stealth_move, withdraw, suppress, smoke, halt, hold_position, posture, mortar_area, mortar_targeted, mortar_ffe, mortar_adjust, mortar_deploy, mortar_undeploy, artillery_fire, artillery_ffe, artillery_adjust.\n"
    "Features: '', treeline, house, wall, rock, brush, high_ground, foxhole, road, cover. Postures: '', defensive, tactical, aggressive, stealth.\n"
    "Doctrines (delegated to 0ms local C++ squad autonomy): '', hold_strict (0m leash, no auto-ordnance), fix_suppress (18m leash, auto-smoke/frag), flank_free (45m LOS/flank leash), assault_push (40m aggressive push), overwatch (42m LOS + 120m auto-pullback, heavy priority), overwatch_hold (14m tight hide + 125m auto-pullback), hq_rear (16m rear cover + 125m auto-pullback), break_contact (95m auto-pullback + smoke).\n"
    "RULES:\n"
    "- Use ONLY real unit IDs (or 'STEEL RAIN' for off-map artillery_fire / artillery_ffe / artillery_adjust) in orders callsigns (never put a Task Force name as a unit ID). Never invent hostiles outside hostiles/spotted_hostiles or grids outside bounds ('EE NN').\n"
    "- COMBINED-ARMS TASK FORCE COMMANDER DOCTRINE:\n"
    "  1. ENEMY AXIS & ROLES: Grids are 'EE NN' (east=EE+1, west=EE-1, north=NN+1, south=NN-1). Read enemy_front (axis_dir=enemy, rear_dir=safe rear). Place command_hq (Task Force Commander HQ + JTAC — your command element & artillery observer!) in protected rear cover/overwatch 1 grid behind frontline squads (posture='defensive', NEVER frontal assault!). Place frontline infantry FORWARD in cover (treeline/wall/house/rock); place mobile_escort (Mk 19 Humvee: 40mm AGL, 40m MIN arming range, 400m sight) on open clear-LOS road or high_ground >=50m from hostiles alongside/behind infantry (NEVER behind a LOS-blocking wall or <40m!); place recon_overwatch (US Sniper Team, 450m M40 range) with action='move', feature='high_ground', posture='tactical' (NEVER stealth_move/Hold Fire!) on a safe elevated flank 150-300m from hostiles (NEVER within 100m of enemies, and HOLD STILL once it has clear LOS!); place fire_support (Redleg light mortar) 1-2 grids behind in rear_dir.\n"
    "  2. REDLEG (ORGANIC LIGHT MORTAR) vs STEEL RAIN (OFF-MAP 155MM HEAVY ARTILLERY):\n"
    "     - Both fire 2 HE spotting rounds first, then await either Fire for Effect (mortar_ffe / artillery_ffe, grid='') OR an adjustment (mortar_adjust / artillery_adjust, grid='EE NN')!\n"
    "     - REDLEG (attached 60mm mortar): fast responsive fire_support (mortar_area/mortar_targeted on hostiles >=35m from friendlies when !mortar_firing). mortar=='packed' cannot fire -> move behind frontline in rear_dir, or mortar_deploy once in rear cover. mortar=='deployed' cannot walk until mortar_undeploy (20s): undeploy whenever advancing >150m or threatened <120m! On tf_mortar_packed -> move rear_dir; on tf_mortar_arrived_rear -> mortar_deploy; on tf_mortar_spotting_complete -> mortar_ffe (if hostiles still on grid) or mortar_adjust (to surviving hostile grid).\n"
    "     - STEEL RAIN (off-map 155mm battery, callsign='STEEL RAIN'): MASSIVE blast (2 spotting -> FFE/adjust -> 6 + 6 shells). Call ['STEEL RAIN','artillery_fire','EE NN','',''] when offmap_arty.ready==true against massed/entrenched hostiles, DShK, or armor (>=55m clear of ALL friendlies!). On tf_arty_spotting_complete -> emit ['STEEL RAIN','artillery_ffe','','',''] (if hostiles still on spotted grid) OR ['STEEL RAIN','artillery_adjust','EE NN','',''] (to shift onto moved/surviving hostiles!). On tf_arty_adjust_window -> shift Barrage 2 if enemies moved.\n"
    "  3. ACTIVE COMBAT (WIN OR WITHDRAW): During contact, fight to win — fix/suppress with one squad + Humvee standoff fire while flanking/bounding another squad to an adjacent covered grid, drop Redleg mortar or Steel Rain 155mm on entrenched hostiles, press to mission_grid when contact breaks, or pop smoke + coordinated withdraw to rear_dir if badly outmatched (strength_pct<45% or heavy casualties/pinned).\n"
    "- Keep radio replies <=14 words addressing 'Actual', ending 'Over.' or 'Out.'."
)


@dataclass(slots=True)
class BrainDecision:
    orders: list[dict[str, Any]] = field(default_factory=list)
    reply_unit: str = "ALPHA 1"
    radio_reply: str = ""
    urgent: bool = False
    mission_summary: str = ""
    task_force: str = ""
    used_llm: bool = False
    latency_ms: float = 0.0
    tf_target: str = ""
    tf_dispatch: str = ""
    tf_ack: str = ""


def normalize_grid(raw: str) -> str:
    digits = re.sub(r"\D+", "", raw or "")
    if len(digits) == 4:
        return f"{digits[:2]} {digits[2:]}"
    if len(digits) == 6:
        return f"{digits[:3]} {digits[3:]}"
    return ""


def sanitize_orders(
    raw_orders: Any,
    state: dict[str, Any],
    max_orders: int = 6,
    *,
    drop_noop_holds: bool = False,
    mortar_firing: bool = False,
    trigger_kind: str = "",
    require_spotted_for_indirect: bool = False,
) -> list[dict[str, str]]:
    """Deterministic trust boundary: validate every action, callsign, grid, feature, posture, sniper standoff, and mortar state lock."""
    if not isinstance(raw_orders, list):
        return []
    known_allies = {str(u.get("callsign", "")).upper(): str(u.get("callsign", "")) for u in state.get("allies", [])}
    ally_by_upper = {str(u.get("callsign", "")).upper(): u for u in state.get("allies", []) if isinstance(u, dict)}
    tf_mem_by_upper: dict[str, dict[str, Any]] = {}
    tf_owner_by_upper: dict[str, dict[str, Any]] = {}
    for tf in state.get("task_forces", []):
        if isinstance(tf, dict):
            if tf.get("mortar_firing"):
                mortar_firing = True
            for m in tf.get("members", []):
                if isinstance(m, dict) and m.get("callsign"):
                    mu = str(m["callsign"]).upper()
                    tf_mem_by_upper[mu] = m
                    tf_owner_by_upper[mu] = tf
    spotted_enemies = [e for e in state.get("enemies", []) if isinstance(e, dict) and e.get("grid4")]
    enemy_coords: list[tuple[int, int]] = []
    for e in spotted_enemies:
        eg = normalize_grid(str(e.get("grid4", "")))
        if len(eg) >= 5:
            enemy_coords.append((int(eg[:2]), int(eg[3:5])))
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
            "suppress", "smoke", "mortar_area", "mortar_targeted", "mortar_adjust",
            "artillery_fire", "artillery_adjust",
        }
        if needs_grid and not grid:
            continue

        # Never allow autonomous/Task-Force AI to blindly shell empty map when ZERO hostiles are spotted!
        if require_spotted_for_indirect and action in {"artillery_fire", "mortar_area", "mortar_targeted"} and not spotted_enemies:
            continue

        # Off-map 155mm Heavy Artillery ("STEEL RAIN") state-machine lock
        if action in {"artillery_fire", "artillery_ffe", "artillery_adjust", "artillery_cancel"}:
            callsign = "STEEL RAIN"
            arty_state = state.get("offmap_arty")
            if isinstance(arty_state, dict):
                arty_ready = bool(arty_state.get("ready", False))
                arty_active = bool(arty_state.get("active", False))
                arty_wait = bool(arty_state.get("awaiting_adjustment", False))
                arty_can_corr = bool(arty_state.get("can_correct", False))
                if action == "artillery_cancel":
                    if not arty_active:
                        continue
                    grid = ""
                elif action == "artillery_ffe":
                    if not arty_wait:
                        continue
                    grid = ""
                elif action == "artillery_fire" and not arty_ready:
                    if arty_active and arty_can_corr:
                        action = "artillery_adjust"
                    else:
                        continue
                elif action == "artillery_adjust" and not (arty_active and arty_can_corr):
                    continue
                if action == "artillery_adjust" and not arty_wait and normalize_grid(str(arty_state.get("target_grid", ""))) == grid:
                    continue  # Skip no-op shift onto the exact same grid already being bombarded!
        if action in {"mortar_ffe", "mortar_adjust"}:
            rl_state = state.get("redleg_arty")
            if isinstance(rl_state, dict):
                if action == "mortar_ffe" and not bool(rl_state.get("awaiting_adjustment", False)):
                    continue
                if action == "mortar_adjust" and not bool(rl_state.get("active", False)):
                    continue

        ally_info = ally_by_upper.get(up)
        tf_mem = tf_mem_by_upper.get(up, {})
        is_moving = bool((ally_info or {}).get("moving") or tf_mem.get("moving"))
        if drop_noop_holds and action in {"hold_position", "halt"} and not is_moving:
            continue  # Never churn radio/orders for a unit that is already stationary!

        feature = str(item.get("feature", "")).strip().lower()
        if feature not in VALID_FEATURES:
            feature = ""
        posture = str(item.get("posture", "")).strip().lower()
        if posture not in VALID_POSTURES:
            posture = ""

        # Physical & state-machine mortar trust boundary:
        # Never interrupt a 20s deploy/undeploy, never stop a walking mortar mid-march, never abort an active
        # barrage unless threatened, never pack a SAFE mortar on another unit's threat trigger, and drop no-ops!
        if ally_info and str(ally_info.get("type", "")).lower() == "mortar":
            mstate = str(ally_info.get("mortar_state") or tf_mem.get("mortar_state") or "").lower()
            m_threatened = bool(tf_mem.get("threatened") or ally_info.get("suppressed") or ally_info.get("pinned"))
            if mstate in {"deploying", "undeploying"}:
                continue  # Let the 20s deploy/pack animation finish uninterrupted!
            if mstate == "deployed" and action == "mortar_deploy":
                continue  # Already deployed — eliminates "Mortar deployed" spam loop!
            if mstate == "packed" and action == "mortar_undeploy":
                continue  # Already packed!
            if trigger_kind == "tf_support_threatened" and action == "mortar_undeploy" and not m_threatened:
                continue  # Another unit (e.g. sniper) triggered support threat — never pack up a safe rear mortar!
            if mstate == "packed" and is_moving and action == "mortar_deploy":
                continue  # Don't stop a walking mortar mid-march before it reaches rear cover!
            if mortar_firing and action in {"mortar_area", "mortar_targeted"}:
                continue  # Already firing an active barrage!
            if mortar_firing and action == "mortar_undeploy" and not m_threatened:
                continue  # Never cancel an active Call-for-Fire barrage unless threatened!
            if mstate == "packed" and action in {"mortar_area", "mortar_targeted"}:
                if is_moving:
                    continue
                action = "mortar_deploy"
                grid = ""
            elif mstate == "deployed" and action in {"move", "take_and_hold", "assault", "bound", "stealth_move", "withdraw"}:
                if mortar_firing and not m_threatened:
                    continue
                action = "mortar_undeploy"
                grid = ""

        # Task Force Sniper trust boundary:
        # 1. Never lock a Task Force sniper into Stealth (Hold Fire) — always engage in Tactical posture on arrival!
        # 2. On battle eval, never interrupt a settled sniper that already has LOS & safe 125-370m standoff!
        # 3. Never walk a sniper onto or adjacent to a spotted hostile grid (prevents hand-to-hand disasters!).
        ally_type = str((ally_info or {}).get("type", "")).lower()
        is_tf_sniper = bool(tf_mem) and (tf_mem.get("role") == "recon_overwatch" or "sniper" in ally_type)
        if is_tf_sniper:
            if trigger_kind == "tf_battle_eval" and action in {"hold_position", "halt"}:
                continue  # Never halt a sniper mid-transit or flip it into Defensive Return-Fire; omitting it lets it shoot!
            if action == "stealth_move":
                action = "move"
                posture = "tactical"
            elif action in {"move", "bound", "take_and_hold"} and posture in {"", "stealth"}:
                posture = "tactical"
            s_threatened = bool(tf_mem.get("threatened") or (ally_info or {}).get("suppressed") or (ally_info or {}).get("pinned"))
            s_threat_m = int(tf_mem.get("nearest_threat_m", -1))
            s_has_los = bool(tf_mem.get("has_los") or tf_mem.get("firing"))
            if (
                trigger_kind in {"tf_battle_eval", "tf_frontline_needs_support", "tf_support_threatened"}
                and action in {"move", "bound", "assault", "take_and_hold"}
                and not s_threatened
            ):
                cur_sg = normalize_grid(str(tf_mem.get("grid4") or (ally_info or {}).get("grid4") or ""))
                if (grid and cur_sg and grid[:5] == cur_sg[:5]) or (
                    trigger_kind == "tf_battle_eval"
                    and (is_moving or (s_has_los and (s_threat_m < 0 or 125 <= s_threat_m <= 370)))
                ):
                    continue  # Never re-order a sniper to its current grid or interrupt settled overwatch LOS!
            if action in {"move", "bound", "assault", "take_and_hold"} and grid and enemy_coords:
                ge, gn = int(grid[:2]), int(grid[3:5])
                min_cheb = min(max(abs(ge - ee), abs(gn - en)) for ee, en in enemy_coords)
                if min_cheb <= 1:
                    safe_g = _choose_sniper_overwatch_grid(tf_owner_by_upper.get(up), state, grid, avoid_current=(not s_has_los or s_threatened))
                    cur_g = normalize_grid(str(tf_mem.get("grid4") or (ally_info or {}).get("grid4") or ""))
                    if not safe_g or safe_g == cur_g:
                        continue
                    grid = safe_g
                    action = "move"
                    feature = "high_ground"
                    posture = "tactical"

        # Never send screening frontline infantry on stealth_move (Hold Fire!) into a firefight,
        # and NEVER halt frontline infantry with stationary 'suppress' when they have NO direct LOS!
        if (
            trigger_kind in {"tf_support_threatened", "tf_battle_eval", "tf_frontline_needs_support"}
            and tf_mem.get("role") == "frontline"
            and action == "stealth_move"
        ):
            action = "move"
            posture = "tactical"
        if tf_mem.get("role") == "frontline" and action == "suppress" and tf_mem.get("has_los") is False:
            ef_s = state.get("suspected_enemy_front") or {}
            rear_d = str(ef_s.get("rear_dir", "west"))
            axis_d = str(ef_s.get("axis_dir", "east"))
            cur_g = normalize_grid(str(tf_mem.get("grid4") or (ally_info or {}).get("grid4") or ""))
            adv_g = _offset_grid_rear(grid, rear_d, state, steps=1) if grid else ""
            if adv_g and adv_g == cur_g:
                adv_g = _offset_grid_lateral(cur_g, axis_d, state, sign=1, steps=1)
            if adv_g:
                action = "move" if trigger_kind == "tf_support_threatened" else "bound"
                grid = adv_g
                feature = "cover"
                posture = "tactical"
            else:
                continue

        # Task Force Command HQ safety clamp: never walk HQ into/adjacent to known hostiles!
        if tf_mem.get("role") == "command_hq" and action in {"move", "bound", "assault", "take_and_hold"} and grid and enemy_coords:
            ge, gn = int(grid[:2]), int(grid[3:5])
            min_cheb_hq = min(max(abs(ge - ee), abs(gn - en)) for ee, en in enemy_coords)
            if min_cheb_hq <= 1:
                ef_s = state.get("suspected_enemy_front") or {}
                rear_d = str(ef_s.get("rear_dir", "west"))
                tf_owner = tf_owner_by_upper.get(up) or {}
                front_g = next((normalize_grid(str(m.get("grid4", ""))) for m in tf_owner.get("members", []) if isinstance(m, dict) and m.get("role") == "frontline" and m.get("grid4")), "")
                safe_hq = _offset_grid_rear(front_g or grid, rear_d, state, steps=1)
                if safe_hq and len(safe_hq) >= 5:
                    se, sn = int(safe_hq[:2]), int(safe_hq[3:5])
                    if min(max(abs(se - ee), abs(sn - en)) for ee, en in enemy_coords) <= 1:
                        safe_hq = _offset_grid_rear(safe_hq, rear_d, state, steps=1)
                cur_hq = normalize_grid(str(tf_mem.get("grid4") or (ally_info or {}).get("grid4") or ""))
                if not safe_hq or safe_hq == cur_hq:
                    continue
                grid = safe_hq
                action = "move"
                feature = "cover"
                posture = "defensive"

        doctrine = str(item.get("doctrine", "")).strip().lower()
        if doctrine not in VALID_DOCTRINES or action in {
            "artillery_fire", "artillery_ffe", "artillery_adjust", "artillery_cancel",
            "mortar_area", "mortar_targeted", "mortar_ffe", "mortar_adjust", "mortar_deploy", "mortar_undeploy",
        }:
            doctrine = ""
        if not doctrine:
            doctrine = infer_default_doctrine(action, str(tf_mem.get("role", "")), str((ally_info or {}).get("type", "")))
        order_out: dict[str, Any] = {
            "callsign": callsign,
            "action": action,
            "grid": grid,
            "feature": feature,
            "posture": posture,
        }
        if doctrine and DOCTRINE_TABLE.get(doctrine):
            order_out["doctrine"] = doctrine
            order_out.update(DOCTRINE_TABLE[doctrine])
        clean.append(order_out)

    # Hard friendly-fire safety & combined-arms fix-and-bombard deconfliction:
    # 1. Indirect fire is NEVER allowed onto a grid currently occupied by friendly units.
    # 2. If a batch orders BOTH indirect fire AND a ground move/assault onto the SAME hostile grid,
    #    convert the ground unit's order to standoff 'suppress' so it pins the enemy while shells drop
    #    instead of walking into its own barrage or discarding the artillery mission!
    occupied_friendly_grids = {
        normalize_grid(str(u.get("grid4", "")))
        for u in state.get("allies", [])
        if isinstance(u, dict) and u.get("grid4")
    }
    enemy_grids = {
        normalize_grid(str(e.get("grid4", "")))
        for e in state.get("enemies", [])
        if isinstance(e, dict) and e.get("grid4")
    }
    indirect_actions = {"mortar_area", "mortar_targeted", "mortar_adjust", "artillery_fire", "artillery_adjust"}
    ground_move_actions = {"move", "take_and_hold", "assault", "bound", "stealth_move"}

    safe_after_occupied: list[dict[str, str]] = []
    shelled_enemy_grids: set[str] = set()
    for item in clean:
        g4 = item["grid"][:5]
        if item["action"] in indirect_actions:
            if g4 in occupied_friendly_grids:
                continue  # Never shell a grid currently occupied by friendlies!
            if g4 in enemy_grids:
                shelled_enemy_grids.add(g4)
        safe_after_occupied.append(item)

    move_dest_grids: set[str] = set()
    for item in safe_after_occupied:
        g4 = item["grid"][:5]
        if item["action"] in ground_move_actions and g4:
            if g4 in shelled_enemy_grids:
                item["action"] = "suppress"
                item["feature"] = ""
                item["posture"] = ""
            else:
                move_dest_grids.add(g4)

    filtered: list[dict[str, str]] = []
    for item in safe_after_occupied:
        if item["action"] in indirect_actions and item["grid"][:5] in move_dest_grids:
            continue  # Drop indirect fire onto a non-hostile grid that friendlies are actively moving into!
        filtered.append(item)
    return filtered


def compact_state_for_prompt(state: dict[str, Any], focus_tf_name: str = "") -> dict[str, Any]:
    """Keep prompt ultra-compact (~350-650 tokens) for fast prefill + decode even at 95% GPU load."""
    allies = []
    for u in state.get("allies", [])[:12]:
        row: dict[str, Any] = {
            "id": u.get("callsign", ""),
            "type": u.get("type", ""),
            "grid": u.get("grid4", ""),
            "hp": u.get("hp_pct", 100),
        }
        if u.get("wia"):
            row["wia"] = u["wia"]
        if u.get("mortar_state"):
            row["mortar"] = u["mortar_state"]
        if u.get("pinned"):
            row["pinned"] = True
        if u.get("suppressed"):
            row["sup"] = True
        if u.get("in_combat"):
            row["combat"] = True
        allies.append(row)

    enemies = []
    for e in state.get("enemies", [])[:8]:
        enemies.append({
            "id": e.get("callsign", ""),
            "type": e.get("type", ""),
            "grid": e.get("grid4", ""),
            "hp": e.get("hp_pct", 100),
        })

    gmin = state.get("grid_min", [10, 10])
    gmax = state.get("grid_max", [19, 18])
    out: dict[str, Any] = {
        "autonomy": state.get("autonomy_mode", "initiative"),
        "grid_bounds": f"{gmin[0]:02d} {gmin[1]:02d} to {gmax[0]:02d} {gmax[1]:02d}",
        "mortar_ammo": state.get("mortar_ammo", 0),
        "friendly_squads": allies,
        "spotted_hostiles": enemies,
    }
    if isinstance(state.get("offmap_arty"), dict):
        out["offmap_arty"] = state["offmap_arty"]
    if isinstance(state.get("suspected_enemy_front"), dict):
        out["suspected_enemy_front"] = state["suspected_enemy_front"]

    raw_tfs = state.get("task_forces")
    if isinstance(raw_tfs, list) and raw_tfs:
        compact_tfs = []
        focus_up = focus_tf_name.strip().upper()
        for tf in raw_tfs:
            if not isinstance(tf, dict):
                continue
            cs = str(tf.get("callsign", "")).strip()
            if focus_up and cs.upper() != focus_up:
                continue
            mems = []
            for m in tf.get("members", []):
                if not isinstance(m, dict):
                    continue
                mrow: dict[str, Any] = {
                    "id": m.get("callsign", ""),
                    "role": m.get("role", ""),
                    "grid": m.get("grid4", ""),
                }
                if m.get("mortar_state"):
                    mrow["mortar"] = m["mortar_state"]
                if m.get("threatened"):
                    mrow["threatened"] = True
                    if m.get("nearest_threat_grid"):
                        mrow["threat_grid"] = m["nearest_threat_grid"]
                if m.get("pinned"):
                    mrow["pinned"] = True
                mems.append(mrow)
            compact_tfs.append({
                "id": cs,
                "lead": tf.get("lead_unit", ""),
                "mission": tf.get("mission", ""),
                "strength_pct": tf.get("strength_pct", 100),
                "members": mems,
            })
        if compact_tfs:
            out["task_forces"] = compact_tfs
    return out


def _offset_grid_rear(grid_str: str, rear_dir: str, state: dict[str, Any], steps: int = 1) -> str:
    """Shift a 4-digit grid N squares in rear_dir, clamped inside grid_bounds."""
    norm = normalize_grid(grid_str)
    if not norm:
        return ""
    e2, n2 = int(norm[:2]), int(norm[3:5])
    dx, dy = {
        "east": (1, 0), "west": (-1, 0), "north": (0, 1), "south": (0, -1),
        "northeast": (1, 1), "northwest": (-1, 1), "southeast": (1, -1), "southwest": (-1, -1),
    }.get((rear_dir or "west").lower(), (-1, 0))
    gmin = state.get("grid_min", [10, 10])
    gmax = state.get("grid_max", [19, 18])
    ne = max(int(gmin[0]), min(int(gmax[0]), e2 + dx * steps))
    nn = max(int(gmin[1]), min(int(gmax[1]), n2 + dy * steps))
    return f"{ne:02d} {nn:02d}"


def _offset_grid_lateral(grid_str: str, axis_dir: str, state: dict[str, Any], sign: int = 1, steps: int = 1) -> str:
    """Shift a 4-digit grid N squares perpendicular to axis_dir (flanking left/right), clamped inside grid_bounds."""
    norm = normalize_grid(grid_str)
    if not norm:
        return ""
    e2, n2 = int(norm[:2]), int(norm[3:5])
    ax, ay = {
        "east": (1, 0), "west": (-1, 0), "north": (0, 1), "south": (0, -1),
        "northeast": (1, 1), "northwest": (-1, 1), "southeast": (1, -1), "southwest": (-1, -1),
    }.get((axis_dir or "east").lower(), (1, 0))
    lx, ly = (-ay * sign, ax * sign)
    gmin = state.get("grid_min", [10, 10])
    gmax = state.get("grid_max", [19, 18])
    ne = max(int(gmin[0]), min(int(gmax[0]), e2 + lx * steps))
    nn = max(int(gmin[1]), min(int(gmax[1]), n2 + ly * steps))
    return f"{ne:02d} {nn:02d}"


def _choose_sniper_overwatch_grid(
    tf_obj: dict[str, Any] | None,
    state: dict[str, Any],
    objective_grid: str = "",
    avoid_current: bool = False,
) -> str:
    """Pick an optimal sniper overwatch grid (150-275m standoff, NEVER <=1 grid from any hostile, lateral rear flank)."""
    gmin = state.get("grid_min", [10, 10])
    gmax = state.get("grid_max", [19, 18])
    ef = state.get("suspected_enemy_front") or {}
    axis_dir = str(ef.get("axis_dir", "east")).lower()
    rear_dir = str(ef.get("rear_dir", "west")).lower()
    dir_vecs = {
        "east": (1, 0), "west": (-1, 0), "north": (0, 1), "south": (0, -1),
        "northeast": (1, 1), "northwest": (-1, 1), "southeast": (1, -1), "southwest": (-1, -1),
    }
    ax, ay = dir_vecs.get(axis_dir, (1, 0))
    rx, ry = dir_vecs.get(rear_dir, (-ax, -ay))
    ax_len = max(1.0, (ax * ax + ay * ay) ** 0.5)
    ux, uy = ax / ax_len, ay / ax_len
    lx, ly = -uy, ux  # Lateral unit vector perpendicular to enemy front axis

    enemy_coords: list[tuple[int, int]] = []
    for e in state.get("enemies", []):
        if isinstance(e, dict) and e.get("grid4"):
            eg = normalize_grid(str(e["grid4"]))
            if len(eg) >= 5:
                enemy_coords.append((int(eg[:2]), int(eg[3:5])))

    sniper_coord: tuple[int, int] | None = None
    front_coords: list[tuple[int, int]] = []
    if isinstance(tf_obj, dict):
        for m in tf_obj.get("members", []):
            if not isinstance(m, dict) or not m.get("grid4"):
                continue
            mg = normalize_grid(str(m["grid4"]))
            if len(mg) < 5:
                continue
            pt = (int(mg[:2]), int(mg[3:5]))
            if m.get("role") == "recon_overwatch":
                sniper_coord = pt
            elif m.get("role") == "frontline":
                front_coords.append(pt)

    ref_g = normalize_grid(objective_grid or str((tf_obj or {}).get("mission_grid", "")))
    if not enemy_coords:
        # Uncontested advance: 1 grid behind objective + 1 grid lateral flank (never ahead of infantry, never miles away!)
        base = ref_g or (f"{front_coords[0][0]:02d} {front_coords[0][1]:02d}" if front_coords else "")
        if not base:
            return ""
        rear_g = _offset_grid_rear(base, rear_dir, state, steps=1) or base
        return _offset_grid_lateral(rear_g, axis_dir, state, sign=1, steps=1) or rear_g

    ce = sum(p[0] for p in enemy_coords) / len(enemy_coords)
    cn = sum(p[1] for p in enemy_coords) / len(enemy_coords)
    if front_coords:
        fe = sum(p[0] for p in front_coords) / len(front_coords)
        fn = sum(p[1] for p in front_coords) / len(front_coords)
    elif len(ref_g) >= 5:
        fe, fn = float(int(ref_g[:2])), float(int(ref_g[3:5]))
    else:
        fe, fn = ce + rx * 2.0, cn + ry * 2.0

    best_score = -1e9
    best_grid = ""
    for e in range(int(gmin[0]), int(gmax[0]) + 1):
        for n in range(int(gmin[1]), int(gmax[1]) + 1):
            min_cheb = min(max(abs(e - ee), abs(n - en)) for ee, en in enemy_coords)
            min_dist = min(((e - ee) ** 2 + (n - en) ** 2) ** 0.5 for ee, en in enemy_coords)
            # Hard standoff boundary: NEVER within 1 grid (~75-100m) of ANY spotted hostile!
            if min_cheb <= 1 or min_dist < 2.1:
                continue
            if avoid_current and sniper_coord is not None and (e, n) == sniper_coord:
                continue
            # Ideal M40 overwatch band: 3.0-5.2 grid squares (150-260m) from nearest hostile
            score = 60.0 - abs(min_dist - 3.6) * 14.0
            if min_dist > 6.2:
                score -= (min_dist - 6.2) * 28.0
            # Prefer behind the enemy-facing axis (in rear_dir of enemy centroid & frontline)
            rear_proj = (e - fe) * (-ux) + (n - fn) * (-uy)
            if rear_proj >= 0.0:
                score += min(rear_proj, 2.5) * 7.0
            else:
                score += rear_proj * 18.0  # Penalize pushing ahead of frontline toward hostiles!
            # Favor a 1-2 grid lateral flank angle so sightlines clear friendly infantry
            lat_off = abs((e - ce) * lx + (n - cn) * ly)
            score += 12.0 - abs(lat_off - 1.6) * 4.5
            # Slight preference for staying on the same side as sniper's current position (avoid map-wide zigzags)
            if sniper_coord is not None:
                travel = ((e - sniper_coord[0]) ** 2 + (n - sniper_coord[1]) ** 2) ** 0.5
                score -= travel * 1.4
            if score > best_score:
                best_score = score
                best_grid = f"{e:02d} {n:02d}"
    return best_grid


def _enemy_type_spoken(enemy_type: str, plural: bool = False) -> str:
    t = (enemy_type or "").strip().lower()
    if "dshk" in t:
        return "heavy machine gun teams" if plural else "heavy machine gun"
    if "sniper" in t:
        return "enemy sniper teams" if plural else "enemy sniper team"
    if "technical" in t:
        return "armed technicals" if plural else "armed technical"
    if "armor" in t or "humvee" in t:
        return "hostile armor" if plural else "hostile vehicle"
    return "hostile squads" if plural else "hostile infantry"


def _doctrine_phrase(doctrine: str) -> str:
    return {
        "flank_free": ", free to flank",
        "assault_push": ", press the attack",
        "fix_suppress": ", fix and suppress",
        "hold_strict": ", hold tight",
        "overwatch": ", overwatch",
        "overwatch_hold": ", hold hidden overwatch",
        "hq_rear": ", rear cover",
        "break_contact": ", smoke and pull back",
    }.get((doctrine or "").strip().lower(), "")


def _ack_intent_for_order(action: str, feature: str) -> str:
    act = (action or "").strip().lower()
    feat = (feature or "").strip().lower()
    return {
        "assault": "assault",
        "bound": "bound",
        "suppress": "suppress",
        "take_and_hold": "take_and_hold",
        "withdraw": "withdraw",
        "smoke": "smoke",
        "mortar_undeploy": "mortar_undeploy",
        "mortar_deploy": "mortar_deploy",
        "hold_position": "hold",
        "move": f"move_{feat}" if feat in {"treeline", "house", "wall", "high_ground"} else "move_calm",
    }.get(act, "move_calm")


def build_tf_order_chatter(
    tf_name: str,
    hq_callsign: str,
    orders: list[dict[str, Any]],
    state: dict[str, Any],
    *,
    trigger_kind: str = "",
    intent: str = "",
) -> list[dict[str, Any]]:
    """Build truthful two-way Commander -> Unit dispatch & Unit -> Commander ack matching exact sanitized orders."""
    if not tf_name or not orders:
        return []

    tf_up = tf_name.strip().upper()
    role_by_upper: dict[str, str] = {}
    for tf in state.get("task_forces", []):
        if isinstance(tf, dict) and str(tf.get("callsign", "")).strip().upper() == tf_up:
            for m in tf.get("members", []):
                if isinstance(m, dict) and m.get("callsign"):
                    role_by_upper[str(m["callsign"]).strip().upper()] = str(m.get("role", "")).lower()
            break

    # Prioritize combat-impactful orders so Commander relays the most tactically meaningful order cleanly!
    action_rank = {
        "assault": 100, "withdraw": 95, "bound": 90, "suppress": 85,
        "take_and_hold": 82, "mortar_area": 78, "mortar_targeted": 78,
        "mortar_undeploy": 72, "mortar_deploy": 72, "smoke": 70,
        "move": 60, "hold_position": 45,
        "artillery_fire": 30, "artillery_adjust": 30, "artillery_ffe": 30,  # Steel Rain has its own CFF audio
    }

    def _score_order(o: dict[str, Any]) -> int:
        cs = str(o.get("callsign", "")).strip().upper()
        act = str(o.get("action", "")).lower()
        role = role_by_upper.get(cs, "")
        sc = action_rank.get(act, 20)
        if role == "command_hq":
            sc -= 50  # HQ doesn't radio itself when other units have orders!
        elif role == "recon_overwatch":
            sc += 8
        elif role == "frontline":
            sc += 12
        return sc

    ranked = sorted(orders, key=_score_order, reverse=True)
    primary = ranked[0]
    target_cs = str(primary.get("callsign", "")).strip()
    act = str(primary.get("action", "")).strip().lower()
    grid = str(primary.get("grid", "")).strip()
    feat = str(primary.get("feature", "")).strip().lower()
    doc = str(primary.get("doctrine", "")).strip().lower()
    if not target_cs or role_by_upper.get(target_cs.upper()) == "command_hq":
        return []

    feat_txt = {
        "treeline": " the treeline at",
        "house": " the compound at",
        "wall": " the wall at",
        "high_ground": " high ground at",
        "rock": " the rocks at",
        "road": " the road at",
        "cover": " cover at",
    }.get(feat, "")
    grid_txt = f" grid {grid}" if grid else ""
    doc_txt = _doctrine_phrase(doc)
    urgent = act in {"assault", "withdraw", "suppress", "smoke", "mortar_area", "mortar_targeted", "artillery_fire"} or trigger_kind in {"tf_support_threatened", "tf_frontline_needs_support"}

    # Check if a second distinct unit has a major complementary order (e.g., infantry assault + sniper overwatch)
    secondary_clause = ""
    if len(ranked) >= 2:
        sec = ranked[1]
        sec_cs = str(sec.get("callsign", "")).strip()
        sec_act = str(sec.get("action", "")).lower()
        sec_g = str(sec.get("grid", "")).strip()
        if sec_cs and sec_cs.upper() != target_cs.upper() and role_by_upper.get(sec_cs.upper()) != "command_hq":
            if sec_act in {"bound", "assault"} and sec_g:
                secondary_clause = f"; {sec_cs} flank {sec_g}"
            elif sec_act == "suppress" and sec_g:
                secondary_clause = f"; {sec_cs} suppress {sec_g}"
            elif role_by_upper.get(sec_cs.upper()) == "recon_overwatch" and sec_g:
                secondary_clause = f"; {sec_cs} overwatch {sec_g}"
            elif sec_act in {"mortar_area", "mortar_targeted"} and sec_g:
                secondary_clause = f"; {sec_cs} fire mission {sec_g}"

    # 1. Commander -> Subordinate crisp tactical dispatch (HQ locked voice, <=9 words for fast TTS!)
    if act == "assault":
        cmd_line = f"{target_cs}, {tf_name}, assault{feat_txt}{grid_txt}{doc_txt}{secondary_clause}. Over."
        ack_line = f"{tf_name}, {target_cs}, copy, assaulting{grid_txt}. Out."
    elif act == "bound":
        cmd_line = f"{target_cs}, {tf_name}, bound to{feat_txt}{grid_txt}{doc_txt}{secondary_clause}. Over."
        ack_line = f"{tf_name}, {target_cs}, roger, bounding{grid_txt}. Out."
    elif act == "suppress":
        cmd_line = f"{target_cs}, {tf_name}, suppress{grid_txt}{secondary_clause}. Over."
        ack_line = f"{tf_name}, {target_cs}, copy, suppressing{grid_txt}. Out."
    elif act == "take_and_hold":
        cmd_line = f"{target_cs}, {tf_name}, take and hold{feat_txt}{grid_txt}{secondary_clause}. Over."
        ack_line = f"{tf_name}, {target_cs}, copy, securing{grid_txt}. Out."
    elif act == "withdraw":
        cmd_line = f"{target_cs}, {tf_name}, break contact to{grid_txt}{secondary_clause}. Over."
        ack_line = f"{tf_name}, {target_cs}, roger, pulling back to{grid_txt}. Out."
    elif act == "smoke":
        cmd_line = f"{target_cs}, {tf_name}, pop smoke on{grid_txt}. Over."
        ack_line = f"{tf_name}, {target_cs}, copy, smoke out{grid_txt}. Out."
    elif act in {"mortar_area", "mortar_targeted"}:
        cmd_line = f"{target_cs}, {tf_name}, fire mission{grid_txt}, HE. Over."
        ack_line = ""  # UE5 Redleg mortar radio already delivers the FDC copy!
    elif act == "mortar_adjust":
        cmd_line = f"{target_cs}, {tf_name}, adjust fire onto{grid_txt}, fire for effect. Over."
        ack_line = ""
    elif act == "mortar_ffe":
        cmd_line = f"{target_cs}, {tf_name}, target confirmed, fire for effect. Over."
        ack_line = ""
    elif act == "mortar_undeploy":
        cmd_line = f"{target_cs}, {tf_name}, pack tubes to displace. Over."
        ack_line = f"{tf_name}, {target_cs}, copy, packing tubes. Out."
    elif act == "mortar_deploy":
        cmd_line = f"{target_cs}, {tf_name}, drop tubes at rear cover. Over."
        ack_line = f"{tf_name}, {target_cs}, roger, laying tubes. Out."
    elif act in {"artillery_fire", "artillery_adjust", "artillery_ffe"}:
        return []  # UE5 Steel Rain 155mm radio already handles battery exchanges!
    elif act == "hold_position":
        cmd_line = f"{target_cs}, {tf_name}, hold position{doc_txt}. Over."
        ack_line = f"{tf_name}, {target_cs}, copy, holding position. Out."
    else:
        role_t = role_by_upper.get(target_cs.upper(), "")
        if role_t == "recon_overwatch":
            cmd_line = f"{target_cs}, {tf_name}, move to{feat_txt or ' overwatch'}{grid_txt}, weapons free{secondary_clause}. Over."
            ack_line = f"{tf_name}, {target_cs}, roger, overwatch{grid_txt}. Out."
        elif intent == "attack":
            cmd_line = f"{target_cs}, {tf_name}, push to{feat_txt}{grid_txt}{doc_txt}{secondary_clause}. Over."
            ack_line = f"{tf_name}, {target_cs}, copy, advancing{grid_txt}. Out."
        else:
            cmd_line = f"{target_cs}, {tf_name}, move to{feat_txt}{grid_txt}{doc_txt}{secondary_clause}. Over."
            ack_line = f"{tf_name}, {target_cs}, roger, moving{grid_txt}. Out."

    exchanges: list[dict[str, Any]] = [{
        "voice_unit": hq_callsign or "HQ 1",
        "display_callsign": f"{tf_name} -> {target_cs}",
        "caption": cmd_line,
        "urgent": urgent,
        "channel": tf_name,
        "net_tag": "TF",
        "priority": 1,
    }]
    if ack_line and target_cs.upper() != "STEEL RAIN":
        exchanges.append({
            "voice_unit": target_cs,
            "display_callsign": f"{target_cs} -> {tf_name}",
            "caption": ack_line,
            "urgent": urgent,
            "channel": tf_name,
            "net_tag": "TF",
            "priority": 1,
            "prebaked_intent": _ack_intent_for_order(act, feat),  # Instant <20ms, 0% GPU locked voice ack!
        })
    return exchanges


def build_tf_contact_chatter(event: dict[str, Any]) -> list[dict[str, Any]]:
    """Build truthful rising-edge Unit -> Task Force Commander initial contact report + instant HQ copy."""
    tf_name = str(event.get("task_force", "")).strip()
    spotter = str(event.get("spotter", "")).strip()
    enemy_type = str(event.get("enemy_type", "infantry")).strip()
    enemy_grid = normalize_grid(str(event.get("enemy_grid", "")))
    bearing = str(event.get("bearing", "")).strip().lower()
    dist_m = int(event.get("dist_m", 0) or 0)
    count = max(1, int(event.get("count", 1) or 1))
    if not tf_name or not spotter:
        return []

    desc = _enemy_type_spoken(enemy_type, plural=(count > 1))
    qty = "Multiple " if count > 1 else ""
    dir_txt = f" {bearing}" if bearing else ""
    grid_txt = f", {enemy_grid}" if enemy_grid else ""
    dist_txt = f", {int(round(dist_m / 10.0) * 10)} meters" if dist_m >= 20 else ""
    report = f"{tf_name}, {spotter}, contact! {qty}{desc}{dir_txt}{grid_txt}{dist_txt}. Over."
    hq_copy = f"{spotter}, {tf_name}, copy contact{grid_txt}. Out."

    return [
        {
            "voice_unit": spotter,
            "display_callsign": f"{spotter} -> {tf_name}",
            "caption": report,
            "urgent": True,
            "channel": tf_name,
            "net_tag": "TF",
            "priority": 1,
        },
        {
            "voice_unit": "HQ 1",
            "display_callsign": f"{tf_name} -> {spotter}",
            "caption": hq_copy,
            "urgent": False,
            "channel": tf_name,
            "net_tag": "TF",
            "priority": 1,
            "prebaked_intent": "tf_reposition",  # Instant <20ms, 0% GPU HQ solid-copy in O4 locked voice!
        },
    ]


def build_tf_field_report_chatter(event: dict[str, Any]) -> dict[str, Any] | None:
    """Build concise Unit -> Commander radio report when 0ms C++ micro-autonomy executes (pullback/smoke)."""
    tf_name = str(event.get("task_force", "")).strip()
    unit = str(event.get("unit", "")).strip()
    kind = str(event.get("kind", "")).strip().lower()
    target_grid = normalize_grid(str(event.get("target_grid", "")))
    dist_m = int(event.get("dist_m", -1) or -1)
    if not tf_name or not unit:
        return None
    is_hq = unit.upper().startswith("HQ") or "COMMAND" in unit.upper()
    if kind == "auto_pullback":
        d_txt = f" at {int(round(dist_m / 10.0) * 10)} meters" if dist_m > 0 else " danger close"
        g_txt = f" to {target_grid}" if target_grid else ""
        if is_hq:
            # HQ IS the Task Force Commander — broadcast to Task Force elements instead of addressing itself!
            return {
                "voice_unit": unit,
                "display_callsign": f"{tf_name} -> ALL",
                "caption": f"All {tf_name} elements, HQ displacing{g_txt}, screen front. Out.",
                "urgent": True,
                "channel": tf_name,
                "net_tag": "TF",
                "priority": 1,
            }
        cap = f"{tf_name}, {unit}, hostiles{d_txt}, displacing{g_txt}. Out."
    elif kind == "auto_smoke":
        g_txt = f" on {target_grid}" if target_grid else ""
        cap = f"{tf_name}, {unit}, under fire, popping smoke{g_txt}. Out."
    else:
        return None
    return {
        "voice_unit": unit,
        "display_callsign": f"{unit} -> {tf_name}",
        "caption": cap,
        "urgent": True,
        "channel": tf_name,
        "net_tag": "TF",
        "priority": 1,
    }


def _extract_dynamic_tf_exchange(
    parsed: dict[str, Any] | None,
    orders: list[dict[str, Any]],
    tf_name: str,
    state: dict[str, Any],
) -> tuple[str, str, str]:
    """Validate optional LLM-authored Commander->Unit (tx) & Unit->Commander (rx) dialogue against surviving sanitized orders."""
    if not isinstance(parsed, dict) or not orders:
        return "", "", ""
    tu = str(parsed.get("tu") or "").strip()
    tx = str(parsed.get("tx") or "").strip()
    rx = str(parsed.get("rx") or "").strip()
    if not tu or not tx:
        return "", "", ""

    tf_up = tf_name.strip().upper()
    role_by_up: dict[str, str] = {}
    for tf in state.get("task_forces", []):
        if isinstance(tf, dict) and str(tf.get("callsign", "")).strip().upper() == tf_up:
            for m in tf.get("members", []):
                if isinstance(m, dict) and m.get("callsign"):
                    role_by_up[str(m["callsign"]).strip().upper()] = str(m.get("role", "")).lower()
            break
    tu_up = tu.upper()
    if tu_up == "STEEL RAIN" or role_by_up.get(tu_up) == "command_hq":
        return "", "", ""

    ordered_match = next((o for o in orders if str(o.get("callsign", "")).strip().upper() == tu_up), None)
    if ordered_match is None:
        return "", "", ""

    # Reject hallucinated mentions of dropped artillery/mortar actions!
    actions = {str(o.get("action", "")).lower() for o in orders}
    low_tx = tx.lower()
    if ("undeploy" in low_tx or "packing" in low_tx) and "mortar_undeploy" not in actions:
        return "", "", ""
    if ("steel rain" in low_tx or "155" in low_tx) and not (actions & {"artillery_fire", "artillery_ffe", "artillery_adjust"}):
        return "", "", ""
    if len(tx.split()) > 20 or len(rx.split()) > 18:
        return "", "", ""

    # Ensure crisp radio endings without double punctuation
    if not re.search(r"\b(over|out)[.!?]*$", tx, re.IGNORECASE):
        tx = tx.rstrip(".!? ") + ". Over."
    if rx and not re.search(r"\b(over|out)[.!?]*$", rx, re.IGNORECASE):
        rx = rx.rstrip(".!? ") + ". Out."
    return str(ordered_match.get("callsign", tu)), tx, rx


def _reconcile_tf_radio_reply(reply: str, orders: list[dict[str, str]], tf_name: str) -> str:
    """Keep radio caption strictly truthful if sanitize_orders dropped an invalid mortar_undeploy or artillery_fire."""
    text = (reply or "").strip()
    if not orders:
        return text
    actions = {str(o.get("action", "")).lower() for o in orders}
    low = text.lower()
    claims_undeploy = ("undeploy" in low or "packing" in low) and "mortar_undeploy" not in actions
    claims_arty = ("steel rain" in low or "artillery" in low) and not (actions & {"artillery_fire", "artillery_ffe", "artillery_adjust", "artillery_cancel"})
    claims_mortar = ("mortar" in low or "redleg" in low) and not (actions & {"mortar_area", "mortar_targeted", "mortar_ffe", "mortar_adjust", "mortar_deploy", "mortar_undeploy"})
    if not (claims_undeploy or claims_arty or claims_mortar):
        return text
    parts = []
    for o in orders[:3]:
        cs = o.get("callsign", "")
        act = o.get("action", "").replace("_", " ")
        g = o.get("grid", "")
        parts.append(f"{cs} {act} {g}".strip())
    return f"Actual, {tf_name}, {'; '.join(parts)}. Out."


def fallback_task_force_orders(
    tf_obj: dict[str, Any] | None,
    grid: str,
    intent: str,
    state: dict[str, Any],
) -> list[dict[str, str]]:
    """Resilient combined-arms fallback if llama-server is offline or times out (never leaves clicks dead!)."""
    norm_g = normalize_grid(grid)
    if not tf_obj or not norm_g:
        return []
    rear_dir = str((state.get("suspected_enemy_front") or {}).get("rear_dir", "west"))
    rear_g = _offset_grid_rear(norm_g, rear_dir, state, steps=1) or norm_g
    is_attack = intent in {"attack", "assault"}
    orders: list[dict[str, str]] = []
    for m in tf_obj.get("members", []):
        if not isinstance(m, dict):
            continue
        cs = str(m.get("callsign", "")).strip()
        role = str(m.get("role", "frontline")).lower()
        mstate = str(m.get("mortar_state", "")).lower()
        dist_obj = int(m.get("dist_to_obj_m", -1))
        if not cs:
            continue
        if role == "command_hq":
            # Task Force Commander HQ + JTAC stays safely 1 grid behind frontline in rear cover with clear observation
            orders.append({"callsign": cs, "action": "move", "grid": rear_g, "feature": "cover", "posture": "defensive"})
        elif role == "fire_support":
            if mstate == "deployed":
                if is_attack and not state.get("mortar_firing"):
                    orders.append({"callsign": cs, "action": "mortar_area", "grid": norm_g, "feature": "", "posture": ""})
                elif dist_obj > 180 or bool(m.get("threatened")):
                    orders.append({"callsign": cs, "action": "mortar_undeploy", "grid": "", "feature": "", "posture": ""})
            elif mstate == "packed":
                orders.append({"callsign": cs, "action": "move", "grid": rear_g, "feature": "cover", "posture": "defensive"})
        elif role == "recon_overwatch":
            sniper_g = _choose_sniper_overwatch_grid(tf_obj, state, norm_g) or rear_g
            orders.append({"callsign": cs, "action": "move", "grid": sniper_g, "feature": "high_ground", "posture": "tactical"})
        elif role == "mobile_escort":
            # Keep Mk 19 Humvee on open clear-LOS standoff (road/high_ground, >=50m from enemies!)
            orders.append({
                "callsign": cs,
                "action": "move",
                "grid": rear_g if is_attack else norm_g,
                "feature": "high_ground",
                "posture": "",
            })
        else:
            orders.append({
                "callsign": cs,
                "action": "assault" if is_attack else "move",
                "grid": norm_g,
                "feature": "cover",
                "posture": "aggressive" if is_attack else "tactical",
            })
    return sanitize_orders(orders, state, max_orders=6)


def pick_cortex_ack_intent(trigger_kind: str, orders: list[dict[str, str]]) -> str:
    """Map Task Force Commander Cortex maneuvers to instant (<40 ms, 0% GPU) locked Qwen3-1.7B voice clips."""
    kind = (trigger_kind or "").strip().lower()
    actions = {str(o.get("action", "")).lower() for o in orders}
    if kind == "tf_mortar_packed":
        return "tf_mortar_move"
    if kind == "tf_mortar_arrived_rear":
        return "tf_mortar_deploy"
    if kind == "tf_support_threatened":
        return "tf_screen"
    if "artillery_adjust" in actions or "mortar_adjust" in actions:
        return "tf_arty_shift"
    if "artillery_fire" in actions or "artillery_ffe" in actions or "mortar_ffe" in actions:
        return "tf_arty_call"
    if "withdraw" in actions:
        return "tf_breaking_contact"
    if "mortar_undeploy" in actions and len(actions) == 1:
        return "tf_mortar_pack"
    if "mortar_deploy" in actions and len(actions) == 1:
        return "tf_mortar_deploy"
    if "mortar_area" in actions or "mortar_targeted" in actions:
        return "tf_support_fire"
    if "bound" in actions or "assault" in actions:
        return "tf_flank"
    if "suppress" in actions:
        return "tf_support_fire"
    return "tf_reposition" if orders else ""


def validate_orders_against_live_state(
    orders: list[dict[str, str]],
    live_state: dict[str, Any],
    *,
    had_hostiles_at_start: bool = False,
    is_battle_eval: bool = False,
    trigger_kind: str = "",
) -> list[dict[str, str]]:
    """Post-LLM freshness gate: cancel stale mortar/suppress/firefight orders if enemies died while LLM was thinking!"""
    if not orders:
        return []
    live_enemies = [e for e in live_state.get("enemies", []) if isinstance(e, dict) and e.get("grid4")]
    if is_battle_eval and had_hostiles_at_start and not live_enemies:
        return []  # All hostiles were eliminated while LLM was running — cancel stale firefight maneuver!

    # Re-check all physical/mortar/sniper/friendly-fire locks against the latest live UE5 state
    rechecked = sanitize_orders(
        orders, live_state, max_orders=len(orders),
        drop_noop_holds=is_battle_eval, trigger_kind=trigger_kind,
        require_spotted_for_indirect=True,
    )
    enemy_coords: list[tuple[int, int]] = []
    for e in live_enemies:
        g = normalize_grid(str(e.get("grid4", "")))
        if len(g) >= 5:
            enemy_coords.append((int(g[:2]), int(g[3:5])))

    fresh: list[dict[str, str]] = []
    for item in rechecked:
        act = item.get("action", "")
        g = item.get("grid", "")
        if act in {"mortar_area", "mortar_targeted", "mortar_adjust", "artillery_fire", "artillery_adjust", "suppress"} and len(g) >= 5:
            ge, gn = int(g[:2]), int(g[3:5])
            has_nearby_enemy = any(abs(ge - ee) <= 1 and abs(gn - en) <= 1 for ee, en in enemy_coords)
            if not has_nearby_enemy:
                continue  # Target grid was already cleared before LLM finished — don't shell empty ground!
        fresh.append(item)
    return fresh


def pick_task_force_ack_intent(orders: list[dict[str, str]], urgent: bool = False) -> str:
    """Map a combined-arms Task Force plan to an instant (<20 ms) callsign-neutral pre-baked ack."""
    actions = {str(o.get("action", "")).lower() for o in orders}
    if "assault" in actions or "mortar_area" in actions or "mortar_targeted" in actions:
        return "tf_assault"
    if "take_and_hold" in actions:
        return "tf_take_and_hold"
    if "withdraw" in actions:
        return "tf_withdraw"
    if "hold_position" in actions or "halt" in actions:
        return "tf_hold"
    if actions & {"move", "bound", "stealth_move", "suppress", "smoke", "mortar_undeploy", "mortar_deploy"}:
        return "tf_move"
    return "tf_move" if orders else ""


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

    if "TASK FORCE FORMED" in intent:
        return unit, "tf_formed", False

    if "ARTILLERY" in intent or "STEEL RAIN" in unit.upper():
        if "ADJUST" in intent or "SHIFT" in intent:
            return "STEEL RAIN", "artillery_adjust", True
        if "CANCEL" in intent or "CHECK FIRE" in intent:
            return "STEEL RAIN", "artillery_cancel", False
        return "STEEL RAIN", "", False

    if "MORTAR" in intent or "REDLEG" in unit.upper():
        if "UNDEPLOYING" in intent:
            return "REDLEG", "mortar_undeploy", False
        if "DEPLOYING" in intent:
            return "REDLEG", "mortar_deploy", False
        return "REDLEG", "move_calm", False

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

    if "TASK FORCE FORMED" in intent:
        return unit, "tf_formed", False

    if "ARTILLERY" in intent or "STEEL RAIN" in unit.upper():
        if "ADJUST" in intent or "SHIFT" in intent:
            return "STEEL RAIN", f"Actual, Steel Rain, solid copy shift fire, next heavy barrage locked on grid {grid}. Out.", True
        if "CANCEL" in intent or "CHECK FIRE" in intent:
            return "STEEL RAIN", "Actual, Steel Rain, check fire, check fire, heavy battery standing down. Out.", False
        return "STEEL RAIN", f"Actual, Steel Rain, heavy 155 mission copied on grid {grid}. Out.", True

    if "MORTAR" in intent or "REDLEG" in unit.upper():
        if "DEPLOYING" in intent:
            return "REDLEG", "Actual, Redleg, solid copy, setting up mortar tubes now, twenty seconds to hot. Out.", False
        if "UNDEPLOYING" in intent:
            return "REDLEG", "Actual, Redleg, copy packing mortar tubes for transport, twenty seconds. Out.", False
        return "REDLEG", f"Actual, Redleg, quick fire mission copied on grid {grid}, hanging rounds now. Out.", False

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

    def __init__(self, enable_llm: bool = True, ctx_size: int = 4096, use_speculative: bool = False) -> None:
        self.enable_llm = enable_llm
        self.ctx_size = ctx_size
        self.use_speculative = use_speculative
        self._proc: subprocess.Popen | None = None
        self._online = False
        self._last_unit_autonomy_at: dict[str, float] = {}
        self._last_global_autonomy_at: float = 0.0
        self._unit_last_ordered_at: dict[str, float] = {}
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
        draft_raw = str(cfg.get("draft_gguf_path", "")).strip()
        draft_gguf = Path(draft_raw) if draft_raw else None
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
            "--flash-attn", "on",
            "--prio", "2",
            "--no-warmup",
        ]
        spec_tag = ""
        if self.use_speculative and draft_gguf is not None and draft_gguf.is_file():
            cmd.extend([
                "--model-draft", str(draft_gguf),
                "--gpu-layers-draft", "99",
                "--spec-draft-n-max", "6",
                "--spec-draft-n-min", "1",
            ])
            spec_tag = f" + draft={draft_gguf.name}"
        log_path = MANIFEST_PATH.parent / "llama_server.log"
        print(f"[BRAIN] Launching local Qwen3-4B Tactical Brain ({gguf.name}{spec_tag}) on TITAN RTX...", flush=True)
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

    def _chat_json(
        self,
        user_prompt: str,
        schema: dict[str, Any],
        max_tokens: int = 160,
        temperature: float = 0.25,
        timeout_s: float = 18.0,
    ) -> tuple[dict[str, Any] | None, float]:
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
            with urllib.request.urlopen(req, timeout=timeout_s) as resp:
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

    def interpret_commander_call(
        self,
        transcript: str,
        state: dict[str, Any],
        fallback_callsign: str = "",
        addressed_tf: dict[str, Any] | None = None,
    ) -> BrainDecision:
        """Interpret natural/multi-unit/Task-Force orders or SitRep questions using Qwen3-4B grounded in UE5 state."""
        tf_name = str(addressed_tf.get("callsign", "")).strip() if isinstance(addressed_tf, dict) else ""
        compact = compact_state_for_prompt(state, focus_tf_name=tf_name)
        if not self._online:
            if SITREP_QUERY_RE.search(transcript):
                unit, reply, urgent = deterministic_sitrep(
                    str(addressed_tf.get("lead_unit", fallback_callsign)) if addressed_tf else fallback_callsign, state
                )
                return BrainDecision(orders=[], reply_unit=tf_name or unit, radio_reply=reply, urgent=urgent, task_force=tf_name, used_llm=False)
            return BrainDecision(orders=[], reply_unit=tf_name or fallback_callsign or "ALPHA 1", radio_reply="", urgent=False, task_force=tf_name, used_llm=False)

        tf_guidance = ""
        if addressed_tf:
            tf_guidance = (
                f"TASK FORCE COMMANDER: {tf_name}. Plan routes & roles for its members in orders[] using unit IDs "
                f"(frontline forward in cover; mobile_escort Humvee on clear-LOS road/high_ground >=50m standoff; "
                f"fire_support mortar 1-2 grids behind in rear_dir or mortar_undeploy if far/exposed); set reply_unit='{tf_name}'.\n"
            )
        prompt = (
            f"STATE: {json.dumps(compact, separators=(',', ':'))}\n"
            f"{tf_guidance}"
            f"CALL: \"{transcript}\"\n"
            "If SitRep/question: orders=[], report exact status. Else put coordinated orders in orders[] (<=6), mission_summary (<=4 words), radio_reply (<=14 words)."
        )
        parsed, ms = self._chat_json(prompt, TACTICAL_RESPONSE_SCHEMA, max_tokens=280, temperature=0.15)
        if not parsed:
            if SITREP_QUERY_RE.search(transcript):
                unit, reply, urgent = deterministic_sitrep(
                    str(addressed_tf.get("lead_unit", fallback_callsign)) if addressed_tf else fallback_callsign, state
                )
                return BrainDecision(orders=[], reply_unit=tf_name or unit, radio_reply=reply, urgent=urgent, task_force=tf_name, used_llm=False, latency_ms=ms)
            return BrainDecision(task_force=tf_name, latency_ms=ms)

        orders = sanitize_orders(parsed.get("orders"), state, max_orders=6)
        reply_unit = tf_name or str(parsed.get("reply_unit") or fallback_callsign or state.get("selected") or "ALPHA 1").strip()
        radio_reply = str(parsed.get("radio_reply") or "").strip()
        urgent = bool(parsed.get("urgent", False))
        mission = str(parsed.get("mission_summary") or "").strip()
        return BrainDecision(
            orders=orders, reply_unit=reply_unit, radio_reply=radio_reply,
            urgent=urgent, mission_summary=mission, task_force=tf_name, used_llm=True, latency_ms=ms,
        )

    def _build_tf_context(
        self,
        tf_obj: dict[str, Any],
        state: dict[str, Any],
        objective_grid: str = "",
        include_offmap_arty: bool = True,
    ) -> tuple[dict[str, Any], list[str]]:
        """Build ultra-compact Task Force Commander context (only this TF + nearby hostiles + enemy_front)."""
        members_compact = []
        member_callsigns: list[str] = []
        for m in tf_obj.get("members", [])[:6]:
            if not isinstance(m, dict):
                continue
            cs = str(m.get("callsign", "")).strip()
            if not cs:
                continue
            member_callsigns.append(cs)
            row: dict[str, Any] = {
                "u": cs,
                "role": m.get("role", ""),
                "grid": m.get("grid4", ""),
                "hp": m.get("hp_pct", 100),
            }
            if m.get("mortar_state"):
                row["mortar"] = m["mortar_state"]
            if m.get("pinned"):
                row["pinned"] = True
            elif m.get("suppressed"):
                row["sup"] = True
            if m.get("moving"):
                row["mov"] = True
            if m.get("firing"):
                row["firing"] = True
            if m.get("has_los") is False and m.get("role") in ("mobile_escort", "frontline", "recon_overwatch"):
                row["los"] = False
            elif m.get("has_los") is True and m.get("role") == "recon_overwatch":
                row["los"] = True
            if m.get("threatened"):
                row["threatened"] = True
            if m.get("nearest_threat_grid") and (m.get("threatened") or m.get("role") == "recon_overwatch"):
                row["threat_g"] = m["nearest_threat_grid"]
            if int(m.get("nearest_threat_m", -1)) >= 0 and (m.get("threatened") or m.get("role") == "recon_overwatch"):
                row["threat_m"] = int(m["nearest_threat_m"])
            if int(m.get("dist_to_front_m", 0)) > 0 and m.get("role") in ("fire_support", "recon_overwatch", "mobile_escort", "command_hq"):
                row["d_front"] = int(m["dist_to_front_m"])
            if int(m.get("dist_to_obj_m", -1)) >= 0:
                row["d_obj"] = int(m["dist_to_obj_m"])
            members_compact.append(row)

        gmin = state.get("grid_min", [10, 10])
        gmax = state.get("grid_max", [19, 18])
        enemy_front = dict(state.get("suspected_enemy_front") or {})
        axis_dir = str(enemy_front.get("axis_dir", "east"))
        rear_dir = str(enemy_front.get("rear_dir", "west"))
        ref_grid = objective_grid or str(tf_obj.get("mission_grid", "")).strip()
        if ref_grid:
            rear_hint = _offset_grid_rear(ref_grid, rear_dir, state, steps=1)
            flank_l = _offset_grid_lateral(ref_grid, axis_dir, state, sign=1, steps=1)
            flank_r = _offset_grid_lateral(ref_grid, axis_dir, state, sign=-1, steps=1)
            if rear_hint:
                enemy_front["rear_of_obj"] = rear_hint
            if flank_l and flank_l != ref_grid:
                enemy_front["flank_left"] = flank_l
            if flank_r and flank_r != ref_grid:
                enemy_front["flank_right"] = flank_r
        sniper_m_raw = next((m for m in tf_obj.get("members", []) if isinstance(m, dict) and m.get("role") == "recon_overwatch"), None)
        sniper_ovw = _choose_sniper_overwatch_grid(
            tf_obj, state, objective_grid=ref_grid,
            avoid_current=bool(sniper_m_raw and (sniper_m_raw.get("has_los") is False or sniper_m_raw.get("threatened"))),
        )
        if sniper_ovw:
            enemy_front["sniper_flank"] = sniper_ovw
        spotted_hostiles = [
            {"id": e.get("callsign", ""), "type": e.get("type", ""), "grid": e.get("grid4", ""), "hp": e.get("hp_pct", 100)}
            for e in state.get("enemies", [])[:6]
        ]
        ctx: dict[str, Any] = {
            "bounds": f"{gmin[0]:02d} {gmin[1]:02d} to {gmax[0]:02d} {gmax[1]:02d}",
            "enemy_front": enemy_front,
            "mortar_ammo": state.get("mortar_ammo", 0),
            "mortar_firing": bool(tf_obj.get("mortar_firing", False)),
            "hostiles": spotted_hostiles,
            "tf": {
                "id": str(tf_obj.get("callsign", "")).strip(),
                "mission": tf_obj.get("mission", ""),
                "mission_grid": tf_obj.get("mission_grid", ""),
                "strength_pct": tf_obj.get("strength_pct", 100),
                "members": members_compact,
            },
        }
        arty = state.get("offmap_arty")
        if isinstance(arty, dict):
            ctx["offmap_arty"] = arty
            has_live_or_active = bool(spotted_hostiles) or bool(arty.get("active"))
            if include_offmap_arty and has_live_or_active and (arty.get("ready") or (arty.get("active") and arty.get("can_correct"))) and "STEEL RAIN" not in member_callsigns:
                member_callsigns.append("STEEL RAIN")
        redleg = state.get("redleg_arty")
        if isinstance(redleg, dict) and redleg.get("active"):
            ctx["redleg_arty"] = redleg
        return ctx, member_callsigns

    def interpret_task_force_click_order(
        self,
        event: dict[str, Any],
        state: dict[str, Any],
        *,
        dynamic_dialogue: bool = False,
    ) -> BrainDecision:
        """Fast combined-arms Task Force Commander plan when General right-clicks map/enemy.

        Uses a Task-Force-scoped minified schema (u/a/g/f/p/d, enum-locked to members) for ~1.5-3.5s
        turnaround even under 98% UE5 GPU load, with resilient enemy-axis fallback if offline/timed out.
        When dynamic_dialogue=True, also generates bespoke situation-aware Commander->Unit (tx) & Unit->Commander (rx)
        lines inside the exact same single LLM call (zero extra round-trip!).
        """
        tf_name = str(event.get("task_force", "")).strip()
        intent = str(event.get("intent", "move")).strip().lower()
        grid = str(event.get("grid", "")).strip()
        target_cs = str(event.get("target_callsign", "")).strip()
        tf_obj = next(
            (t for t in state.get("task_forces", []) if isinstance(t, dict) and str(t.get("callsign", "")).upper() == tf_name.upper()),
            None,
        )
        mission_label = f"{intent.upper()} {grid}".strip()
        if not self._online or not tf_obj:
            fb = fallback_task_force_orders(tf_obj, grid, intent, state)
            return BrainDecision(
                orders=fb, reply_unit=tf_name, task_force=tf_name,
                mission_summary=mission_label,
                radio_reply=f"{tf_name}, executing {mission_label}. Out.",
                urgent=(intent == "attack"), used_llm=False,
            )

        is_attack = bool(target_cs) or intent in {"attack", "assault"}
        has_spotted_enemies = bool(state.get("enemies"))
        # NEVER allow off-map Steel Rain on routine MOVE clicks or when zero hostiles are spotted!
        tf_ctx, member_callsigns = self._build_tf_context(
            tf_obj, state, objective_grid=grid, include_offmap_arty=(is_attack and has_spotted_enemies),
        )
        physical_count = sum(1 for cs in member_callsigns if cs.upper() != "STEEL RAIN")
        ef = tf_ctx.get("enemy_front") or {}
        rear_hint = str(ef.get("rear_of_obj", grid))
        flank_hint = str(ef.get("flank_right") or ef.get("flank_left") or grid)
        sniper_hint = str(ef.get("sniper_flank") or rear_hint)
        front_ids = [m["u"] for m in tf_ctx["tf"]["members"] if m.get("role") == "frontline"]
        inf_spread = (
            f"SPREAD frontline squads across DIFFERENT grids — put {front_ids[0]} at {grid} and {front_ids[1]} on lateral flank {flank_hint} (posture='tactical', NEVER stack both on one spot!)"
            if len(front_ids) >= 2
            else f"frontline infantry -> move to {grid} in cover (posture='tactical')"
        )
        hq_rule = f"command_hq (HQ + JTAC) -> move WITH Task Force to protected rear cover at {rear_hint} (feature='cover', posture='defensive', NEVER frontal assault!); "
        if is_attack:
            goal = f"ATTACK {target_cs or 'hostiles'} at {grid}"
            role_rules = (
                f"{inf_spread} (action='assault'/'bound', cover='treeline'/'wall'); "
                f"{hq_rule}"
                f"mobile_escort (Mk 19 Humvee) -> move to clear-LOS road/high_ground at {rear_hint} (>=50m standoff); "
                f"recon_overwatch (Sniper) -> action='move' (feature='high_ground', posture='tactical' — NEVER stealth_move!) to safe overwatch at {sniper_hint}; "
                f"fire_support (mortar): if deployed & !mortar_firing & hostiles spotted -> mortar_area on {grid} (only if no friendly in {grid}); if packed -> move to {rear_hint}; if deploying/undeploying -> hold_position."
            )
        else:
            goal = f"MOVE to {grid} (advance — do NOT fire mortars or artillery on {grid}!)"
            role_rules = (
                f"{inf_spread}; "
                f"{hq_rule}"
                f"mobile_escort (Mk 19 Humvee) -> move WITH Task Force to {rear_hint} on open road/high_ground (clear LOS); "
                f"recon_overwatch (Sniper) -> action='move' WITH Task Force to elevated high_ground flank at {sniper_hint} (feature='high_ground', posture='tactical' — NEVER stealth_move!); "
                f"fire_support (mortar): if deployed & (d_obj>150 or threatened) -> mortar_undeploy (g='') to pack and displace! "
                f"If packed -> move to {rear_hint} behind frontline; if deploying/undeploying -> hold_position; if deployed & d_obj<=150 -> hold_position."
            )
        if dynamic_dialogue:
            dlg_tail = (
                f'Also set tu=lead combat subordinate callsign, tx=gritty natural radio order from {tf_name} to tu matching its exact order/grid (7-11 words, ending "Over."), '
                f'rx=natural in-character readback from tu to {tf_name} reflecting terrain/situation (6-9 words, ending "Out."). '
                'Output SINGLE-LINE minified JSON: {"o":[["ALPHA 1","move","16 15","treeline","tactical","flank_free"]],"tu":"ALPHA 1","tx":"...","rx":"..."}'
            )
        else:
            dlg_tail = 'Output SINGLE-LINE minified JSON with NO newlines/spaces: {"o":[["ALPHA 1","move","16 15","treeline","tactical","flank_free"]]}'
        prompt = (
            f"STATE:{json.dumps(tf_ctx, separators=(',', ':'))}\n"
            f"GENERAL ORDER: {tf_name} -> {goal}. As Task Force Commander, emit 1 tuple [callsign,action,grid,feature,posture,doctrine] per member: "
            f"{role_rules}\n"
            'Set doctrine per role (frontline: flank_free/assault_push/fix_suppress/hold_strict; sniper/Humvee: overwatch; HQ: hq_rear; mortar: ""). '
            f"{dlg_tail}"
        )
        schema = build_compact_click_schema(member_callsigns, min_orders=physical_count, dynamic_dialogue=dynamic_dialogue)
        parsed, ms = self._chat_json(
            prompt, schema,
            max_tokens=256 if dynamic_dialogue else 192,
            temperature=0.32 if dynamic_dialogue else 0.1,
            timeout_s=18.0,
        )
        expanded = _expand_compact_orders(parsed.get("o")) if parsed else []
        orders = sanitize_orders(
            expanded, state, max_orders=len(member_callsigns) or 6,
            drop_noop_holds=True, require_spotted_for_indirect=True,
        )
        # Ensure physical command_hq advances behind the Task Force even if Qwen omitted it
        hq_mem = next((m for m in tf_obj.get("members", []) if isinstance(m, dict) and m.get("role") == "command_hq"), None)
        if hq_mem and rear_hint:
            hq_cs = str(hq_mem.get("callsign", "")).strip()
            hq_cur = normalize_grid(str(hq_mem.get("grid4", "")))
            if hq_cs and hq_cur != rear_hint and not any(o["callsign"].upper() == hq_cs.upper() for o in orders):
                orders.append({
                    "callsign": hq_cs, "action": "move", "grid": rear_hint, "feature": "cover", "posture": "defensive",
                    "doctrine": "hq_rear", **DOCTRINE_TABLE["hq_rear"],
                })
        used_llm = bool(parsed and orders)
        if not orders:
            orders = fallback_task_force_orders(tf_obj, grid, intent, state)
        tf_target, tf_dispatch, tf_ack = _extract_dynamic_tf_exchange(parsed, orders, tf_name, state) if dynamic_dialogue else ("", "", "")
        now_m = time.monotonic()
        for o in orders:
            self._unit_last_ordered_at[str(o.get("callsign", "")).upper()] = now_m
        return BrainDecision(
            orders=orders,
            reply_unit=tf_name,
            radio_reply=f"Actual, {tf_name}, executing {mission_label}. Out.",
            urgent=(intent == "attack"),
            mission_summary=mission_label,
            task_force=tf_name,
            used_llm=used_llm,
            latency_ms=ms,
            tf_target=tf_target,
            tf_dispatch=tf_dispatch,
            tf_ack=tf_ack,
        )

    def craft_order_readback(
        self,
        event: dict[str, Any],
        state: dict[str, Any],
        *,
        force_dynamic: bool = False,
    ) -> BrainDecision:
        """Produce a concise, state-grounded spoken readback right after UE5 executes or refuses a commander order."""
        unit, tmpl_reply, tmpl_urgent = deterministic_readback(event, state)
        spot = str(event.get("spot", ""))
        ok = bool(event.get("ok", True))
        # In fast mode, use instant deterministic template for clean routine acks; in dynamic mode, craft live situational speech!
        needs_nuance = force_dynamic or (not ok) or spot.upper().startswith("NO ") or tmpl_urgent
        if not self._online or not needs_nuance:
            return BrainDecision(reply_unit=unit, radio_reply=tmpl_reply, urgent=tmpl_urgent, used_llm=False)

        compact = compact_state_for_prompt(state)
        prompt = (
            f"STATE: {json.dumps(compact, separators=(',', ':'))}\n"
            f"ORDER EXECUTION RESULT: {json.dumps(event, separators=(',', ':'))}\n"
            f"Write ONE crisp, natural, situation-aware military radio reply (6-12 words) from {unit} to Actual reporting this exact result "
            "(include the exact grid digits if present, reflect terrain, cover, combat stress, or refusal truthfully). "
            "End with 'Out.' if executing or 'Over.' if refused/requesting support."
        )
        parsed, ms = self._chat_json(prompt, READBACK_SCHEMA, max_tokens=56, temperature=0.45 if force_dynamic else 0.3)
        if not parsed or not str(parsed.get("radio_reply", "")).strip():
            return BrainDecision(reply_unit=unit, radio_reply=tmpl_reply, urgent=tmpl_urgent, used_llm=False, latency_ms=ms)
        return BrainDecision(
            reply_unit=unit,
            radio_reply=str(parsed["radio_reply"]).strip(),
            urgent=bool(parsed.get("urgent", tmpl_urgent)),
            used_llm=True,
            latency_ms=ms,
        )

    def craft_dynamic_contact_dialogue(
        self,
        event: dict[str, Any],
        state: dict[str, Any],
    ) -> tuple[list[dict[str, Any]], float]:
        """Generate bespoke situation-aware Initial Contact report & HQ copy via Qwen3-4B (with instant deterministic fallback)."""
        fallback = build_tf_contact_chatter(event)
        for line in fallback:
            line.pop("prebaked_intent", None)
        if not self._online or not fallback:
            return fallback, 0.0

        tf_name = str(event.get("task_force", "")).strip()
        spotter = str(event.get("spotter", "")).strip()
        enemy_type = _enemy_type_spoken(str(event.get("enemy_type", "infantry")), plural=(int(event.get("count", 1) or 1) > 1))
        enemy_grid = normalize_grid(str(event.get("enemy_grid", "")))
        bearing = str(event.get("bearing", "")).strip().lower()
        dist_m = int(round(int(event.get("dist_m", 0) or 0) / 10.0) * 10)
        count = max(1, int(event.get("count", 1) or 1))
        in_cover = bool(event.get("in_cover", False))
        ally = next((u for u in state.get("allies", []) if str(u.get("callsign", "")).upper() == spotter.upper()), {})
        ctx = {
            "tf": tf_name, "spotter": spotter, "spotter_type": ally.get("type", ""),
            "spotter_sup": bool(ally.get("suppressed") or ally.get("pinned")),
            "enemy": enemy_type, "count": count, "grid": enemy_grid,
            "dir": bearing, "dist_m": dist_m, "enemy_cover": in_cover,
        }
        prompt = (
            f"CONTACT:{json.dumps(ctx, separators=(',', ':'))}\n"
            f"Write an authentic two-way military tactical radio contact exchange:\n"
            f"- spotter_line: urgent 8-12 word call from {spotter} to {tf_name} reporting this exact contact ({enemy_type}, {bearing}, grid {enemy_grid}, {dist_m}m, cover={in_cover}). End 'Over.'\n"
            f"- hq_copy: crisp 5-8 word reply from {tf_name} acknowledging {spotter} on grid {enemy_grid}. End 'Out.'\n"
            'Single-line minified JSON: {"spotter_line":"...","hq_copy":"..."}'
        )
        parsed, ms = self._chat_json(prompt, DYNAMIC_CONTACT_SCHEMA, max_tokens=72, temperature=0.45, timeout_s=4.5)
        if not parsed:
            return fallback, ms
        s_line = str(parsed.get("spotter_line") or "").strip()
        h_line = str(parsed.get("hq_copy") or "").strip()
        if not s_line or len(s_line.split()) > 20 or (enemy_grid and enemy_grid not in normalize_grid(s_line) and enemy_grid not in s_line):
            # If LLM dropped the exact grid digits, preserve grounded fallback for accuracy!
            if not s_line or len(s_line.split()) > 20:
                return fallback, ms
        if not re.search(r"\b(over|out)[.!?]*$", s_line, re.IGNORECASE):
            s_line = s_line.rstrip(".!? ") + ". Over."
        if h_line and not re.search(r"\b(over|out)[.!?]*$", h_line, re.IGNORECASE):
            h_line = h_line.rstrip(".!? ") + ". Out."
        out: list[dict[str, Any]] = [{
            "voice_unit": spotter,
            "display_callsign": f"{spotter} -> {tf_name}",
            "caption": s_line,
            "urgent": True,
            "channel": tf_name,
            "net_tag": "TF",
            "priority": 1,
        }]
        if h_line:
            out.append({
                "voice_unit": "HQ 1",
                "display_callsign": f"{tf_name} -> {spotter}",
                "caption": h_line,
                "urgent": False,
                "channel": tf_name,
                "net_tag": "TF",
                "priority": 1,
            })
        return out, ms

    def craft_dynamic_field_report(
        self,
        event: dict[str, Any],
        state: dict[str, Any],
    ) -> tuple[dict[str, Any] | None, float]:
        """Generate bespoke situation-aware Unit->Commander radio call for 0ms C++ pullback/smoke actions."""
        fallback = build_tf_field_report_chatter(event)
        if not self._online or fallback is None:
            return fallback, 0.0
        tf_name = str(event.get("task_force", "")).strip()
        unit = str(event.get("unit", "")).strip()
        is_hq = unit.upper().startswith("HQ") or "COMMAND" in unit.upper()
        ctx = {
            "tf": tf_name, "unit": unit, "is_hq": is_hq,
            "kind": event.get("kind", ""), "detail": event.get("detail", ""),
            "target_grid": normalize_grid(str(event.get("target_grid", ""))),
            "dist_m": int(event.get("dist_m", -1) or -1),
        }
        who = f"All {tf_name} elements from {tf_name} HQ" if is_hq else f"{unit} calling {tf_name}"
        prompt = (
            f"FIELD_EVENT:{json.dumps(ctx, separators=(',', ':'))}\n"
            f"Write ONE urgent 7-11 word combat radio transmission ({who}) reporting this exact action and grid. End 'Out.'\n"
            'Single-line minified JSON: {"line":"..."}'
        )
        parsed, ms = self._chat_json(prompt, DYNAMIC_FIELD_REPORT_SCHEMA, max_tokens=44, temperature=0.45, timeout_s=3.5)
        if not parsed:
            return fallback, ms
        line = str(parsed.get("line") or "").strip()
        if not line or len(line.split()) > 18:
            return fallback, ms
        if not re.search(r"\b(over|out)[.!?]*$", line, re.IGNORECASE):
            line = line.rstrip(".!? ") + ". Out."
        out = dict(fallback)
        out["caption"] = line
        return out, ms

    def evaluate_tactical_trigger(
        self,
        trigger: dict[str, Any],
        state: dict[str, Any],
        *,
        dynamic_dialogue: bool = False,
    ) -> BrainDecision | None:
        """Async Squad & Task Force Commander Cortex: continuous tactical maneuver, support, mortar displace, or withdrawal."""
        now = time.monotonic()
        unit = str(trigger.get("unit") or "ALPHA 1").strip()
        tf_name = str(trigger.get("task_force") or "").strip()
        force_init = bool(trigger.get("force_initiative", False)) or bool(tf_name)
        kind = str(trigger.get("trigger") or "").strip().lower()
        if state.get("paused"):
            return None

        # Never drop critical deterministic mortar displace handoffs or spotting-complete windows!
        is_mortar_chain = kind in {"tf_mortar_packed", "tf_mortar_arrived_rear"}
        is_arty_window = kind in {"tf_arty_adjust_window", "tf_arty_spotting_complete", "tf_mortar_spotting_complete"}
        is_tf_urgent = kind in {"tf_support_threatened", "tf_frontline_needs_support", "tf_arty_adjust_window", "tf_arty_spotting_complete", "tf_mortar_spotting_complete"}
        is_tf_eval = (kind == "tf_battle_eval")
        global_cd = 0.0 if (is_mortar_chain or is_arty_window) else (5.0 if is_tf_urgent else (8.0 if is_tf_eval else 12.0))
        unit_cd = 2.0 if (is_mortar_chain or is_arty_window) else (9.0 if is_tf_urgent else (11.0 if is_tf_eval else 18.0))
        cd_key = (f"{tf_name}:{kind}" if (tf_name and (is_mortar_chain or is_arty_window)) else (tf_name or unit)).upper()
        if (now - self._last_global_autonomy_at) < global_cd:
            return None
        if (now - self._last_unit_autonomy_at.get(cd_key, 0.0)) < unit_cd:
            return None

        autonomy_mode = "initiative" if force_init else str(state.get("autonomy_mode", "initiative")).lower()
        tf_obj = next(
            (t for t in state.get("task_forces", []) if isinstance(t, dict) and str(t.get("callsign", "")).upper() == tf_name.upper()),
            None,
        ) if tf_name else None

        # Instant (<1 ms, 0% GPU!) deterministic spotting-complete handoff for Task Force AI fire missions:
        # After 2 spotting rounds splash, if live hostiles remain on the spotted grid -> immediate Fire for Effect!
        # If hostiles shifted to another safe non-friendly grid -> immediate adjustment onto surviving hostiles!
        if tf_name and tf_obj is not None and kind in {"tf_arty_spotting_complete", "tf_mortar_spotting_complete"}:
            is_heavy = (kind == "tf_arty_spotting_complete")
            arty_obj = (state.get("offmap_arty") if is_heavy else state.get("redleg_arty")) or {}
            if bool(arty_obj.get("awaiting_adjustment", False)):
                raw_tg = str(arty_obj.get("target_grid") or arty_obj.get("target_grid6") or "")
                tg4 = normalize_grid(raw_tg)[:5]
                if len(re.sub(r"\D+", "", raw_tg)) == 6:
                    d6 = re.sub(r"\D+", "", raw_tg)
                    tg4 = f"{d6[:2]} {d6[3:5]}"
                occupied_friendly = {
                    normalize_grid(str(u.get("grid4", "")))[:5]
                    for u in state.get("allies", [])
                    if isinstance(u, dict) and u.get("grid4")
                }
                live_enemy_grids = [
                    normalize_grid(str(e.get("grid4", "")))[:5]
                    for e in state.get("enemies", [])
                    if isinstance(e, dict) and e.get("grid4")
                ]
                safe_enemy_grids = [g for g in live_enemy_grids if g and g not in occupied_friendly]
                fire_cs = "STEEL RAIN" if is_heavy else next(
                    (str(m.get("callsign", "")).strip() for m in tf_obj.get("members", []) if isinstance(m, dict) and m.get("role") == "fire_support"),
                    "REDLEG 1",
                )
                self._last_global_autonomy_at = now
                self._last_unit_autonomy_at[cd_key] = now
                if tg4 and tg4 in safe_enemy_grids:
                    return BrainDecision(
                        orders=[{"callsign": fire_cs, "action": "artillery_ffe" if is_heavy else "mortar_ffe", "grid": "", "feature": "", "posture": ""}],
                        reply_unit=tf_name,
                        radio_reply=f"{fire_cs}, target confirmed on {tg4}, fire for effect. Out.",
                        urgent=True, task_force=tf_name, used_llm=False, latency_ms=0.0,
                    )
                if safe_enemy_grids:
                    # Pick the enemy grid closest to the spotting impact (shortest OT correction!)
                    best_g = safe_enemy_grids[0]
                    if len(tg4) == 5:
                        te, tn = int(tg4[:2]), int(tg4[3:5])
                        best_g = min(safe_enemy_grids, key=lambda g: abs(int(g[:2]) - te) + abs(int(g[3:5]) - tn))
                    return BrainDecision(
                        orders=[{"callsign": fire_cs, "action": "artillery_adjust" if is_heavy else "mortar_adjust", "grid": best_g, "feature": "", "posture": ""}],
                        reply_unit=tf_name,
                        radio_reply=f"{fire_cs}, hostiles shifted to {best_g}, adjust and fire for effect. Out.",
                        urgent=True, task_force=tf_name, used_llm=False, latency_ms=0.0,
                    )
                if is_heavy:
                    # All hostiles cleared while spotting rounds were in flight -> cleanly check fire instead of wedging Steel Rain!
                    return BrainDecision(
                        orders=[{"callsign": "STEEL RAIN", "action": "artillery_cancel", "grid": "", "feature": "", "posture": ""}],
                        reply_unit=tf_name,
                        radio_reply="Steel Rain, check fire, sector clear. Out.",
                        urgent=False, task_force=tf_name, used_llm=False, latency_ms=0.0,
                    )
                return None  # All hostiles eliminated by the 2 spotting rounds — C++ auto-stands-down Redleg cleanly!

        # Instant (<1 ms, 0% GPU!) deterministic mortar displacement handoffs (saves 13.5s LLM + 32s TTS!)
        if tf_name and tf_obj is not None and is_mortar_chain:
            members = tf_obj.get("members", [])
            mortar_m = next((m for m in members if isinstance(m, dict) and m.get("role") == "fire_support"), None)
            if mortar_m and str(mortar_m.get("mortar_state", "")).lower() == "packed":
                m_cs = str(mortar_m.get("callsign", "")).strip()
                if kind == "tf_mortar_packed":
                    front_m = next((m for m in members if isinstance(m, dict) and m.get("role") == "frontline" and m.get("grid4")), None)
                    ref_g = str((front_m or {}).get("grid4") or tf_obj.get("mission_grid") or mortar_m.get("grid4") or "")
                    rear_dir = str((state.get("suspected_enemy_front") or {}).get("rear_dir", "west"))
                    rear_g = _offset_grid_rear(ref_g, rear_dir, state, steps=1) or normalize_grid(ref_g)
                    if m_cs and rear_g:
                        self._last_global_autonomy_at = now
                        self._last_unit_autonomy_at[cd_key] = now
                        return BrainDecision(
                            orders=[{"callsign": m_cs, "action": "move", "grid": rear_g, "feature": "cover", "posture": "defensive"}],
                            reply_unit=tf_name,
                            radio_reply=f"Actual, {tf_name} mortars displacing to rear cover {rear_g}. Out.",
                            urgent=False, task_force=tf_name, used_llm=False, latency_ms=0.0,
                        )
                elif kind == "tf_mortar_arrived_rear" and not bool(mortar_m.get("moving")):
                    if m_cs:
                        self._last_global_autonomy_at = now
                        self._last_unit_autonomy_at[cd_key] = now
                        return BrainDecision(
                            orders=[{"callsign": m_cs, "action": "mortar_deploy", "grid": "", "feature": "", "posture": ""}],
                            reply_unit=tf_name,
                            radio_reply=f"Actual, {tf_name} mortars in rear cover, laying tubes now. Out.",
                            urgent=False, task_force=tf_name, used_llm=False, latency_ms=0.0,
                        )

        if not self._online:
            detail = str(trigger.get("detail", "")).strip()
            ally = next((u for u in state.get("allies", []) if str(u.get("callsign", "")).upper() == unit.upper()), {})
            grid = str(ally.get("grid4", "")).replace("AB ", "")
            speaker = tf_name or unit
            urgent = kind in {"pinned", "wia", "contact_heavy", "tf_support_threatened", "tf_frontline_needs_support"}
            if kind == "tf_battle_eval":
                return None  # Periodic Commander OODA loop requires live Qwen3-4B reasoning
            if kind == "tf_support_threatened":
                msg = f"Actual, {speaker}, support asset under threat near {grid}, shifting escorts to screen! Over."
            elif kind == "tf_frontline_needs_support":
                msg = f"Actual, {speaker}, frontline taking heavy fire at {grid}, tasking organic support now! Over."
            elif kind == "tf_mortar_packed":
                msg = f"Actual, {speaker}, mortars packed, repositioning behind frontline. Out."
            elif kind == "tf_mortar_arrived_rear":
                msg = f"Actual, {speaker}, mortars in rear cover, deploying tubes now. Out."
            elif kind == "pinned":
                msg = f"Actual, {speaker} in grid {grid}, we are pinned down under heavy fire, need smoke or flank support. Over."
            elif kind == "wia":
                msg = f"Actual, {speaker} in grid {grid}, man down, rendering buddy aid and holding perimeter. Over."
            elif kind == "contact_heavy":
                msg = f"Actual, {speaker}, spotted {detail or 'heavy hostile'} in sector, requesting guidance. Over."
            elif kind == "arrived_defensive":
                msg = f"Actual, {speaker}, on objective grid {grid}, locked in defensive posture. Out."
            else:
                return None
            self._last_global_autonomy_at = now
            self._last_unit_autonomy_at[cd_key] = now
            return BrainDecision(orders=[], reply_unit=speaker, radio_reply=msg, urgent=urgent, task_force=tf_name, used_llm=False)

        # Ultra-fast Task Force Commander path (minified TF-scoped schema, enum-locked to members!)
        if tf_name and tf_obj is not None:
            tf_ctx, member_callsigns = self._build_tf_context(tf_obj, state)
            if kind == "tf_battle_eval":
                members_list = tf_ctx["tf"]["members"]
                strength = int(tf_ctx["tf"].get("strength_pct", 100))
                front_mems = [m for m in members_list if m.get("role") == "frontline"]
                pinned_front = sum(1 for m in front_mems if m.get("pinned"))
                total_front = max(1, len(front_mems))
                hostiles = tf_ctx.get("hostiles", [])
                ef = tf_ctx.get("enemy_front") or {}
                axis_dir = str(ef.get("axis_dir", "east"))
                rear_dir = str(ef.get("rear_dir", "west"))
                sample_front_g = next((m.get("grid", "") for m in front_mems if m.get("grid")), "")
                withdraw_g = _offset_grid_rear(sample_front_g, rear_dir, state, steps=2) if sample_front_g else ""
                losing = (strength < 48) or (pinned_front >= total_front and len(hostiles) >= 2 and strength < 65)

                # Explicit diagnostics so Qwen maneuvers ALL roles cleanly (with sniper hold-still & HQ follow-up!)
                front_grids = [m.get("grid", "") for m in front_mems if m.get("grid")]
                inf_stacked = (len(front_grids) >= 2 and len(set(front_grids)) < len(front_grids))
                inf_static = (len(front_mems) >= 2 and not any(m.get("mov") for m in front_mems))
                flank_alt = _offset_grid_lateral(sample_front_g, axis_dir, state, sign=-1, steps=1) if sample_front_g else ""
                # Pick the frontline squad that has NOT been re-tasked recently (prevents jerking one squad 7x in a row!)
                sorted_front = sorted(front_mems, key=lambda m: self._unit_last_ordered_at.get(str(m.get("u", "")).upper(), 0.0))
                maneuver_sq = sorted_front[0] if sorted_front else None
                fix_sq = sorted_front[1] if len(sorted_front) >= 2 else None
                sniper_mem = next((m for m in members_list if m.get("role") == "recon_overwatch"), None)
                s_threat_m = int(sniper_mem.get("threat_m", -1)) if sniper_mem else -1
                s_too_close = bool(sniper_mem and (sniper_mem.get("threatened") or (0 <= s_threat_m < 125)))
                s_too_far = bool(sniper_mem and s_threat_m > 360)
                s_no_los = bool(sniper_mem and sniper_mem.get("los") is False)
                sniper_needs_move = bool(sniper_mem and not sniper_mem.get("mov") and (s_too_close or s_no_los or s_too_far))
                sniper_target_g = str(ef.get("sniper_flank") or _choose_sniper_overwatch_grid(tf_obj, state))
                hq_mem = next((m for m in members_list if m.get("role") == "command_hq"), None)
                hq_rear_g = _offset_grid_rear(sample_front_g, rear_dir, state, steps=1) if sample_front_g else str(ef.get("rear_of_obj", ""))
                hq_needs_move = bool(hq_mem and not hq_mem.get("mov") and hq_rear_g and (hq_mem.get("threatened") or int(hq_mem.get("d_front", 0)) > 140))

                if losing:
                    tf_directive = (
                        f"ASSESSMENT: CRITICAL — {tf_name} IS LOSING (strength={strength}%, {pinned_front}/{total_front} frontline pinned vs {len(hostiles)} hostiles)! "
                        f"EXECUTE TACTICAL WITHDRAWAL NOW to preserve the Task Force: order smoke from infantry on enemy front AND withdraw ALL units west/rear_dir toward {withdraw_g or rear_dir} (mortar_undeploy only if mortar=='deployed'). "
                        f"Report breaking contact to Actual in r (set urg=true)."
                    )
                elif not hostiles:
                    mgrid = tf_ctx["tf"].get("mission_grid", "")
                    hq_clear_hint = (
                        f" Advance {hq_mem['u']} to rear cover {hq_rear_g} (posture='defensive')."
                        if hq_needs_move and hq_mem else ""
                    )
                    tf_directive = (
                        f"ASSESSMENT: SECTOR CLEAR ({tf_name}). Only emit orders if stopped units genuinely need to move to '{mgrid}', a PACKED stationary mortar needs to move/deploy, or HQ is stranded behind.{hq_clear_hint} "
                        "NEVER re-order an already deployed mortar, NEVER fire mortars/artillery with 0 hostiles, and NEVER pull units backward! If positioned well, return o=[] and r=''!"
                    )
                else:
                    if (inf_stacked or inf_static) and maneuver_sq and fix_sq:
                        inf_hint = (
                            f"- INFANTRY MANEUVER (PRIORITY!): Frontline squads are {'STACKED on ' + sample_front_g if inf_stacked else 'static'}! "
                            f"NEVER order 'suppress' on a squad with los==false — advance/bound squads with los==false into cover to get LOS! "
                            f"Fix with {fix_sq['u']} (only suppress if los!=false, else move/bound closer) AND order {maneuver_sq['u']} to BOUND/FLANK to {flank_alt or 'an adjacent lateral cover grid'} (posture='tactical')!\n"
                        )
                    else:
                        inf_hint = "- INFANTRY: NEVER order 'suppress' on a squad with los==false (advance/bound into cover to establish LOS first!). Fix with a squad that has LOS while flanking with an idle squad.\n"
                    if sniper_needs_move and sniper_mem and sniper_target_g:
                        why_sn = "DANGER CLOSE (<125m) — pull back immediately" if s_too_close else ("out of effective range (>360m)" if s_too_far else "blocked LOS")
                        sniper_hint = (
                            f"- SNIPER OVERWATCH ({why_sn}): Order {sniper_mem['u']} action='move' (feature='high_ground', posture='tactical' — NEVER stealth_move!) to safe overwatch {sniper_target_g} (150-275m standoff)!\n"
                        )
                    elif sniper_mem:
                        sniper_hint = f"- SNIPER OVERWATCH: {sniper_mem['u']} is already positioned — OMIT {sniper_mem['u']} from o[] (do NOT emit move or hold_position) so it stays prone and shoots!\n"
                    else:
                        sniper_hint = ""
                    hq_hint = (
                        f"- COMMAND HQ: {hq_mem['u']} is {'threatened' if hq_mem.get('threatened') else 'stranded behind (>140m)'} -> move to protected rear cover {hq_rear_g} (feature='cover', posture='defensive').\n"
                        if hq_needs_move and hq_mem and hq_rear_g
                        else ""
                    )
                    arty = tf_ctx.get("offmap_arty") or {}
                    arty_hint = ""
                    if arty.get("active") and arty.get("can_correct"):
                        arty_hint = (
                            f"- STEEL RAIN (ACTIVE at {arty.get('target_grid','')}): If hostiles on {arty.get('target_grid','')} are dead/shifted while other hostiles survive on a safe grid, "
                            "emit ['STEEL RAIN','artillery_adjust','EE NN','',''] to shift the next 6-round 155mm barrage!\n"
                        )
                    elif arty.get("ready") and len(hostiles) >= 2:
                        arty_hint = (
                            "- STEEL RAIN (OFF-MAP 155MM READY — HIGH PRIORITY vs MASSED/HEAVY HOSTILES!): Emit ['STEEL RAIN','artillery_fire','EE NN','',''] on the densest hostile grid (NEVER a friendly grid!), "
                            "and keep infantry suppressing or flanking an ADJACENT grid (NEVER move/assault infantry INTO the shelled grid!).\n"
                        )
                    tf_directive = (
                        f"ASSESSMENT: ACTIVE FIREFIGHT ({tf_name}, strength={strength}%, {len(hostiles)} hostiles). Coordinate ALL combat roles (1 to 4 orders):\n"
                        f"{inf_hint}"
                        f"{sniper_hint}"
                        f"{hq_hint}"
                        "- HUMVEE: Only move mobile_escort if los==false or !firing (to clear-LOS road/high_ground >=50m from hostiles); if already firing cleanly, leave it firing!\n"
                        "- REDLEG (LIGHT MORTAR): NEVER touch mortar if mortar is 'deploying', 'undeploying', moving, or mortar_firing==true! "
                        "If mortar=='deployed' & !mortar_firing & mortar_ammo>0 -> mortar_area on a hostile grid (NEVER a friendly grid)! "
                        "If mortar=='packed' & !mov -> move to rear cover behind frontline or mortar_deploy once in rear cover.\n"
                        f"{arty_hint}"
                        "- Report your maneuver crisply to Actual in r (<=12 words)."
                    )
            elif kind == "tf_arty_spotting_complete":
                arty = tf_ctx.get("offmap_arty") or {}
                cur_g = str(arty.get("target_grid", "")).strip()
                tf_directive = (
                    f"STEEL RAIN 2 SPOTTING ROUNDS SPLASHED ({tf_name}) at {cur_g}. "
                    f"Inspect live hostiles: if hostiles are still at {cur_g} -> emit ['STEEL RAIN','artillery_ffe','','',''] for immediate 6+6 Fire for Effect! "
                    f"If hostiles shifted to another safe non-friendly grid -> emit ['STEEL RAIN','artillery_adjust','EE NN','',''] to adjust onto them and fire for effect!"
                )
            elif kind == "tf_mortar_spotting_complete":
                rl = tf_ctx.get("redleg_arty") or {}
                mortar_cs = next((m["u"] for m in tf_ctx["tf"]["members"] if m.get("role") == "fire_support"), "REDLEG 1")
                cur_g = str(rl.get("target_grid6", ""))[:5].strip()
                tf_directive = (
                    f"REDLEG 2 SPOTTING ROUNDS SPLASHED ({tf_name}) near {cur_g}. "
                    f"Inspect live hostiles: if hostiles remain on target -> emit ['{mortar_cs}','mortar_ffe','','',''] for immediate Fire for Effect! "
                    f"If hostiles shifted to another safe non-friendly grid -> emit ['{mortar_cs}','mortar_adjust','EE NN','',''] to adjust onto them and fire for effect!"
                )
            elif kind == "tf_arty_adjust_window":
                arty = tf_ctx.get("offmap_arty") or {}
                cur_g = str(arty.get("target_grid", "")).strip()
                tf_directive = (
                    f"STEEL RAIN BARRAGE 2 CORRECTION WINDOW ({tf_name}): Barrage 1 just splashed on {cur_g}. "
                    f"Barrage 2 (6x 155mm) fires next! Inspect hostiles: if enemies moved away from {cur_g} or {cur_g} is clear while other hostiles survive on a safe non-friendly grid, "
                    f"emit ['STEEL RAIN','artillery_adjust','EE NN','',''] to shift Barrage 2 onto the surviving hostiles! "
                    f"If hostiles are still at {cur_g}, emit o=[] and r='' to let Barrage 2 hammer {cur_g} again."
                )
            elif kind == "tf_support_threatened":
                thr_unit = str(trigger.get("threatened_support", "")).strip()
                thr_mem = next((m for m in tf_ctx["tf"]["members"] if m.get("u", "").upper() == thr_unit.upper()), None)
                thr_role = str((thr_mem or {}).get("role", ""))
                safe_rear = str((tf_ctx.get("enemy_front") or {}).get("sniper_flank") or (tf_ctx.get("enemy_front") or {}).get("rear_of_obj") or "")
                if thr_role == "fire_support":
                    tf_directive = (
                        f"MORTAR THREATENED ({tf_name}: {thr_unit}): Divert frontline infantry / mobile_escort to intercept/screen immediately "
                        "(use move/bound into cover if los==false, suppress ONLY if los!=false, NEVER stealth_move!), "
                        f"and order {thr_unit} mortar_undeploy ONLY if it is deployed & danger-close (<115m) or taking fire!"
                    )
                else:
                    tf_directive = (
                        f"SUPPORT ASSET THREATENED ({tf_name}: {thr_unit or 'support'}): DO NOT undeploy REDLEG mortar (mortar is NOT the threatened unit)! "
                        f"Pull {thr_unit or 'the threatened unit'} back to safe rear overwatch {safe_rear} (action='move', posture='tactical' for sniper or 'defensive' for HQ) "
                        "AND screen/intercept with frontline infantry using move/bound into cover if los==false (suppress ONLY if los!=false, NEVER stealth_move!)."
                    )
            elif kind == "tf_frontline_needs_support":
                tf_directive = (
                    f"FRONTLINE UNDER FIRE ({tf_name}): Task attached deployed mortar (mortar_area if !mortar_firing), clear-LOS Humvee (suppress/high_ground), "
                    "and sniper overwatch on the threat while unengaged infantry flanks or pops smoke!"
                )
            elif kind == "tf_mortar_packed":
                tf_directive = (
                    f"MORTAR PACKED ({tf_name}): Order the packed mortar to move to a covered grid 1-2 squares behind frontline in rear_dir."
                )
            elif kind == "tf_mortar_arrived_rear":
                tf_directive = (
                    f"MORTAR IN REAR COVER ({tf_name}): Order mortar_deploy so tubes set up behind frontline."
                )
            else:
                tf_directive = f"TASK FORCE EVENT ({tf_name}): Coordinate members to handle trigger."

            if dynamic_dialogue:
                trig_tail = (
                    f'Output SINGLE-LINE minified JSON {{"o":[["callsign","action","EE NN","feature","posture","doctrine"]],"r":"...","urg":false,"tu":"ALPHA 1","tx":"...","rx":"..."}} '
                    f'(r=report to Actual <=12 words or "" if o=[]; tu=lead ordered subordinate or ""; tx=gritty situational order from {tf_name} to tu matching exact action/grid, 7-11 words ending "Over."; rx=natural readback from tu to {tf_name}, 6-9 words ending "Out.").'
                )
            else:
                trig_tail = (
                    f'Output SINGLE-LINE minified JSON {{"o":[["callsign","action","EE NN","feature","posture","doctrine"]],"r":"...","urg":false}} '
                    f"(r=radio report from {tf_name} to Actual <=12 words, or '' if o=[])."
                )
            prompt = (
                f"STATE:{json.dumps(tf_ctx, separators=(',', ':'))}\n"
                f"EVENT:{json.dumps(trigger, separators=(',', ':'))}\n"
                f"{tf_directive}\n"
                f"{trig_tail}"
            )
            schema = build_compact_tf_trigger_schema(member_callsigns, dynamic_dialogue=dynamic_dialogue)
            parsed, ms = self._chat_json(
                prompt, schema,
                max_tokens=264 if dynamic_dialogue else 192,
                temperature=0.35 if dynamic_dialogue else 0.2,
                timeout_s=18.0,
            )
            if not parsed:
                return None
            expanded = _expand_compact_orders(parsed.get("o"))
            orders = sanitize_orders(
                expanded,
                state,
                max_orders=len(member_callsigns) or 6,
                drop_noop_holds=(kind == "tf_battle_eval"),
                mortar_firing=bool(tf_obj.get("mortar_firing", False)),
                trigger_kind=kind,
                require_spotted_for_indirect=True,
            )
            # Safety backstop: if a sniper is danger-close/threatened and Qwen didn't pull it back, force immediate disengagement!
            if kind in {"tf_battle_eval", "tf_support_threatened"}:
                sn_raw = next((m for m in tf_obj.get("members", []) if isinstance(m, dict) and m.get("role") == "recon_overwatch"), None)
                if sn_raw and not sn_raw.get("moving"):
                    sn_cs = str(sn_raw.get("callsign", "")).strip()
                    sn_tm = int(sn_raw.get("nearest_threat_m", -1))
                    if sn_cs and (sn_raw.get("threatened") or (0 <= sn_tm < 125)) and not any(o["callsign"].upper() == sn_cs.upper() for o in orders):
                        pull_g = _choose_sniper_overwatch_grid(tf_obj, state, avoid_current=True)
                        if pull_g:
                            orders.append({
                                "callsign": sn_cs, "action": "move", "grid": pull_g, "feature": "high_ground", "posture": "tactical",
                                "doctrine": "overwatch", **DOCTRINE_TABLE["overwatch"],
                            })
            radio_reply = _reconcile_tf_radio_reply(str(parsed.get("r") or "").strip(), orders, tf_name)
            urgent = bool(parsed.get("urg", is_tf_urgent))
            if kind in {"tf_battle_eval", "tf_arty_adjust_window"} and not orders:
                return None  # Silent no-op when all orders were redundant/filtered or current plan is running smoothly!
            if not radio_reply and not orders:
                return None
            tf_target, tf_dispatch, tf_ack = _extract_dynamic_tf_exchange(parsed, orders, tf_name, state) if dynamic_dialogue else ("", "", "")
            self._last_global_autonomy_at = now
            self._last_unit_autonomy_at[cd_key] = now
            for o in orders:
                self._unit_last_ordered_at[str(o.get("callsign", "")).upper()] = now
            return BrainDecision(
                orders=orders, reply_unit=tf_name, radio_reply=radio_reply,
                urgent=urgent, task_force=tf_name, used_llm=True, latency_ms=ms,
                tf_target=tf_target, tf_dispatch=tf_dispatch, tf_ack=tf_ack,
            )

        compact = compact_state_for_prompt(state)
        if autonomy_mode == "strict":
            doctrine_rule = (
                "DOCTRINE = STRICT ORDERS: You MUST return orders=[] (do NOT move or spend smoke/ammo autonomously). "
                "Only transmit a brief radio report / request to Actual ending in 'Over.'."
            )
        else:
            doctrine_rule = (
                "DOCTRINE = MISSION COMMAND (INITIATIVE): Act immediately! Populate orders[] with 1 to 2 concrete coordinated orders "
                "when friendly squads can respond (e.g., pinned squad pops smoke on the hostile grid, and an unengaged sister squad suppresses "
                "the hostile grid or bounds to an adjacent flanking grid). Example order: "
                "{\"callsign\":\"BRAVO 1\",\"action\":\"suppress\",\"grid\":\"15 12\",\"feature\":\"\",\"posture\":\"\"}. "
                "Never move a deployed mortar without undeploying. Your radio_reply must report the EXACT action placed in orders[]."
            )
        speaker_label = tf_name or unit
        prompt = (
            f"STATE: {json.dumps(compact, separators=(',', ':'))}\n"
            f"BATTLEFIELD TRIGGER: {json.dumps(trigger, separators=(',', ':'))}\n"
            f"{doctrine_rule}\n"
            f"Speak as {speaker_label} calling Actual on tactical radio (<=14 words). Single-line minified JSON."
        )
        parsed, ms = self._chat_json(prompt, TACTICAL_RESPONSE_SCHEMA, max_tokens=260, temperature=0.2)
        if not parsed:
            return None

        orders = [] if autonomy_mode == "strict" else sanitize_orders(parsed.get("orders"), state, max_orders=2)
        reply_unit = tf_name or str(parsed.get("reply_unit") or unit).strip()
        radio_reply = str(parsed.get("radio_reply") or "").strip()
        urgent = bool(parsed.get("urgent", kind in {"pinned", "wia", "contact_heavy"}))
        mission = str(parsed.get("mission_summary") or "").strip()
        if not radio_reply and not orders:
            return None

        self._last_global_autonomy_at = now
        self._last_unit_autonomy_at[cd_key] = now
        return BrainDecision(
            orders=orders, reply_unit=reply_unit, radio_reply=radio_reply,
            urgent=urgent, mission_summary=mission, task_force=tf_name, used_llm=True, latency_ms=ms,
        )
