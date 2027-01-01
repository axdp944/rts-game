"""Deterministic military voice-command parser for ModernCombatRTS.

Converts raw STT transcripts into validated JSON command payloads for UE5
(127.0.0.1:17771): movement over 4-digit (10m) or 6-digit (1m) numeric grids,
tactical intents ("take and hold", "assault", "bound", "stealth", "withdraw",
"suppress", "halt", "hold position", posture switches), and mortar orders.
"""

from __future__ import annotations

import difflib
import re
from dataclasses import asdict, dataclass, field

WHISPER_INITIAL_PROMPT = (
    "Military tactical radio orders: HQ 1, Command 1, Task Force Commander, Alpha 1, Bravo 1, Charlie 1, Longbow 1, Sniper 1, Redleg 1, Redleg, Mortar 1, "
    "Rover 1, Rover 2, Humvee, Jackal 1, BlackHawk, Chalk 1, Steel Rain, Viper 6, all squads. "
    "Task force callsigns: Delta 1, Delta 4, Echo 2, Foxtrot 3, Golf 5, Hotel 6, Dagger 1, Hammer 1, group 1. "
    "Hostile targets: Cinder 1, Cinder 2, Cinder 3, Cinder 4, Cinder 5, DShK 1, Technical, Taliban sniper. "
    "Grid reference Alpha Bravo, zero, one, two, three, four, five, six, seven, eight, niner. "
    "Combine, form task force, rename group, disband. "
    "Move to the treeline at, move to the house at, building, compound, stone wall, sandbags, "
    "boulders, rocks, high ground, ridge, hilltop, brush, foxhole, road, hard cover. "
    "Attack Cinder 2, engage, pop smoke on, suppress, assault grid, take and hold grid, bound to grid, "
    "flank to grid, fall back to grid, stealth recon grid, hold position, halt, go defensive, "
    "tactical posture, aggressive posture, deploy mortars, undeploy mortars, fire mission, HE, high explosive, "
    "fire for effect, left one hundred, right two hundred, add one hundred, drop two hundred, shift fire, check fire."
)

TASK_FORCE_NAME_WORDS = (
    "delta", "echo", "foxtrot", "golf", "hotel", "india", "juliet", "kilo", "lima", "mike",
    "november", "oscar", "papa", "quebec", "romeo", "sierra", "tango", "uniform", "victor",
    "whiskey", "xray", "yankee", "zulu", "dagger", "hammer", "sabre", "saber", "viper",
    "titan", "ghost", "reaper", "warden", "spear", "anvil", "falcon", "wolf", "havoc", "odin",
)

def build_dynamic_whisper_prompt(state: dict | None) -> str:
    """Append active custom Task Force callsigns from UE5 state_sync so Whisper transcribes them accurately."""
    if not state or not isinstance(state.get("task_forces"), list):
        return WHISPER_INITIAL_PROMPT
    names = [str(tf.get("callsign", "")).strip() for tf in state["task_forces"] if isinstance(tf, dict) and tf.get("callsign")]
    if not names:
        return WHISPER_INITIAL_PROMPT
    return f"{WHISPER_INITIAL_PROMPT} Active task forces: {', '.join(names)}."

NATO_LETTERS: dict[str, str] = {
    "alpha": "A", "alfa": "A", "bravo": "B", "charlie": "C", "delta": "D",
    "echo": "E", "foxtrot": "F", "golf": "G", "hotel": "H", "india": "I",
    "juliet": "J", "juliett": "J", "kilo": "K", "lima": "L", "mike": "M",
    "november": "N", "oscar": "O", "papa": "P", "quebec": "Q", "romeo": "R",
    "sierra": "S", "tango": "T", "uniform": "U", "victor": "V", "whiskey": "W",
    "xray": "X", "yankee": "Y", "zulu": "Z",
}

SINGLE_DIGITS: dict[str, str] = {
    "zero": "0", "oh": "0", "o": "0",
    "one": "1", "won": "1",
    "two": "2", "too": "2",
    "three": "3", "tree": "3",
    "four": "4", "fower": "4",
    "five": "5", "fife": "5",
    "six": "6",
    "seven": "7",
    "eight": "8",
    "nine": "9", "niner": "9",
}

TEENS: dict[str, str] = {
    "ten": "10", "eleven": "11", "twelve": "12", "thirteen": "13",
    "fourteen": "14", "fifteen": "15", "sixteen": "16",
    "seventeen": "17", "eighteen": "18", "nineteen": "19",
}

TENS: dict[str, int] = {
    "twenty": 20, "thirty": 30, "forty": 40, "fourty": 40, "fifty": 50,
    "sixty": 60, "seventy": 70, "eighty": 80, "ninety": 90,
}

CALLSIGN_WORDS = (
    "hq", "command", "commander",
    "alpha", "alfa", "bravo", "charlie", "delta",
    "sniper", "marksman", "redleg", "red leg", "mortar", "mortars", "steel rain", "artillery",
    "rover", "humvee", "jackal", "blackhawk", "black hawk", "chalk",
    "armor", "tank",
)


@dataclass(slots=True)
class ParsedVoiceOrder:
    action: str
    callsign: str = ""
    grid: str = ""
    precision_m: int = 0
    feature: str = ""
    posture: str = ""
    slot: int = 0
    members: list[str] = field(default_factory=list)
    ammo: str = "HE"
    shift_right: int = 0
    shift_add: int = 0
    transcript: str = ""
    error: str = ""

    def to_dict(self) -> dict[str, object]:
        return asdict(self)


FEATURE_PATTERNS: tuple[tuple[str, str], ...] = (
    ("treeline",    r"\b(tree\s*line|treeline|trees|woods|wood\s*line|forest|orchard|copse)\b"),
    ("house",       r"\b(house|houses|building|buildings|compound|structure|roof|rooftop|courtyard|village)\b"),
    ("wall",        r"\b(stone\s+wall|jersey\s+wall|wall|walls|sandbag|sandbags|hesco|barricade|berm)\b"),
    ("rock",        r"\b(boulder|boulders|rock|rocks|rocky|rubble)\b"),
    ("foxhole",     r"\b(foxhole|foxholes|trench|pit|emplacement)\b"),
    ("high_ground", r"\b(high\s+ground|hill\s*top|hill|ridge|crest|elevation|overlook)\b"),
    ("brush",       r"\b(brush|bushes|tall\s+grass|grass|cornfield|foliage|concealment)\b"),
    ("road",        r"\b(road|street|highway|crossing|path)\b"),
    ("cover",       r"\b(hard\s+cover|cover|wreck|wreckage)\b"),
)


def _extract_feature(text: str) -> str:
    for name, pattern in FEATURE_PATTERNS:
        if re.search(pattern, text):
            return name
    return ""


def _clean_text(text: str) -> str:
    s = text.lower().strip()
    s = re.sub(r"[\u2013\u2014\-/]", " ", s)
    s = re.sub(r"[^a-z0-9\s]", " ", s)
    return re.sub(r"\s+", " ", s).strip()


def _extract_grid_digits(fragment: str) -> tuple[str, str]:
    """Extract numeric grid digits from a grid fragment (after 'grid' / 'coordinates').

    Returns (digits, optional_error). Strips optional 2-letter MGRS square prefix (e.g. 'alpha bravo' / 'ab').
    """
    tokens = fragment.split()
    if not tokens:
        return "", ""

    # Skip leading filler words ("reference", "ref", "square", "at", "to", "point", "coords")
    idx = 0
    while idx < len(tokens) and tokens[idx] in ("reference", "ref", "square", "at", "to", "point", "coord", "coords", "coordinates"):
        idx += 1

    # Skip optional 2-letter MGRS prefix ("alpha bravo" or "ab")
    if idx + 1 < len(tokens) and tokens[idx] in NATO_LETTERS and tokens[idx + 1] in NATO_LETTERS:
        idx += 2
    elif idx < len(tokens) and re.fullmatch(r"[a-z]{2}", tokens[idx]) and tokens[idx] not in ("oh", "to"):
        idx += 1
    elif idx < len(tokens) and re.fullmatch(r"[a-z]{2}\d{4,6}", tokens[idx]):
        digits = tokens[idx][2:]
        return digits, ""

    digits_out: list[str] = []
    i = idx
    while i < len(tokens):
        tok = tokens[i]
        if tok in ("over", "out", "roger", "copy", "and", "fire", "for", "effect", "now", "please"):
            if digits_out:
                break
            i += 1
            continue
        if tok.isdigit():
            digits_out.append(tok)
            i += 1
            continue
        if tok in TENS:
            base = TENS[tok]
            if i + 1 < len(tokens) and tokens[i + 1] in SINGLE_DIGITS and tokens[i + 1] != "zero":
                digits_out.append(str(base + int(SINGLE_DIGITS[tokens[i + 1]])))
                i += 2
            else:
                digits_out.append(str(base))
                i += 1
            continue
        if tok in TEENS:
            digits_out.append(TEENS[tok])
            i += 1
            continue
        if tok in SINGLE_DIGITS:
            digits_out.append(SINGLE_DIGITS[tok])
            i += 1
            continue
        if tok == "hundred" and digits_out:
            digits_out.append("00")
            i += 1
            continue
        # Stop scanning once non-number words resume after collecting digits
        if digits_out:
            break
        i += 1

    joined = "".join(digits_out)
    if not joined:
        return "", ""
    if len(joined) in (4, 6):
        return joined, ""
    return "", f"Expected 4-digit (10m) or 6-digit (1m) grid reference, got {len(joined)} digits ({joined})"


def _extract_callsign(prefix_text: str) -> str:
    """Resolve an allied unit callsign from text preceding any 'grid' clause."""
    if re.search(r"\b(all squads|all units|all elements|everyone|all teams)\b", prefix_text):
        return "ALL"

    # Multi-word callsigns first
    if re.search(r"\bsteel rain\b", prefix_text):
        return "STEEL RAIN"
    if re.search(r"\bblack\s*hawk\b", prefix_text):
        return "BLACKHAWK"
    m_red = re.search(r"\bred\s*leg(?:\s+(one|won|two|three|four|five|six|seven|eight|nine|niner|[1-9]))?\b", prefix_text)
    if m_red:
        num_tok = m_red.group(1)
        if num_tok:
            digit = num_tok if num_tok.isdigit() else SINGLE_DIGITS.get(num_tok, "")
            if digit:
                return f"REDLEG {digit}"
        return "REDLEG"

    # Standard callsign + optional unit number ("hq 1", "command 1", "alpha 1", "bravo", "longbow 1", "redleg 1", "mortar 1")
    pat = re.compile(
        r"\b(hq|command|commander|alpha|alfa|bravo|charlie|delta|longbow|sniper|marksman|redleg|mortar|mortars|rover|humvee|jackal|chalk|armor|tank)"
        r"(?:\s+(one|won|two|three|four|five|six|seven|eight|nine|niner|[1-9]))?\b"
    )
    m = pat.search(prefix_text)
    if not m:
        return ""
    base = m.group(1)
    num_tok = m.group(2)
    canonical = {
        "hq": "HQ", "command": "HQ", "commander": "HQ",
        "alfa": "ALPHA", "alpha": "ALPHA", "bravo": "BRAVO", "charlie": "CHARLIE",
        "delta": "DELTA", "longbow": "LONGBOW", "sniper": "SNIPER", "marksman": "SNIPER",
        "redleg": "REDLEG", "mortar": "MORTAR", "mortars": "MORTAR", "rover": "ROVER",
        "humvee": "HUMVEE", "jackal": "JACKAL", "chalk": "CHALK",
        "armor": "ROVER", "tank": "ROVER",
    }[base]
    if num_tok:
        digit = num_tok if num_tok.isdigit() else SINGLE_DIGITS.get(num_tok, "")
        if digit:
            return f"{canonical} {digit}"
    return canonical


ENEMY_PHONETIC_ALIASES: dict[str, str] = {
    "center": "cinder", "sender": "cinder", "sinder": "cinder", "cynder": "cinder",
    "synder": "cinder", "tinder": "cinder", "cinda": "cinder", "scenter": "cinder",
    "senter": "cinder", "sinter": "cinder", "zinder": "cinder", "cinders": "cinder", "centers": "cinder",
    "dushka": "dshk", "dishka": "dshk", "dashka": "dshk", "dshka": "dshk", "dsk": "dshk",
}


def _resolve_spotted_enemy_grid(cleaned: str, state: dict | None, prefer_pinpoint: bool = False) -> tuple[str, int, str]:
    """Instant (<0.5 ms) lookup of a player-spotted enemy callsign (e.g. 'cinder 2' -> grid) from UE5 state_sync.

    Includes phonetic/fuzzy matching so common Whisper mishearings ('Center 2', 'Sender to', 'Dushka 1')
    still resolve deterministically without paying a multi-second LLM round-trip.
    """
    if not state or not isinstance(state.get("enemies"), list):
        return "", 0, ""

    # Normalize phonetic enemy aliases + spoken digits (including 'cinder to' -> 'cinder 2')
    raw_tokens = cleaned.replace("dash k", "dshk").split()
    norm_tokens: list[str] = []
    for tok in raw_tokens:
        mapped = ENEMY_PHONETIC_ALIASES.get(tok, tok)
        if mapped == "to" and norm_tokens and norm_tokens[-1] in ("cinder", "dshk", "technical", "sniper", "viper", "taliban"):
            mapped = "2"
        else:
            mapped = SINGLE_DIGITS.get(mapped, mapped)
        norm_tokens.append(mapped)
    norm_text = " ".join(norm_tokens)

    best_exact: dict | None = None
    best_fuzzy: dict | None = None
    best_prefix: dict | None = None
    for enemy in state.get("enemies", []):
        if not isinstance(enemy, dict):
            continue
        ecall = _clean_text(str(enemy.get("callsign", "")))
        if not ecall:
            continue
        if re.search(rf"\b{re.escape(ecall)}\b", norm_text):
            best_exact = enemy
            break
        eparts = ecall.split()
        base = eparts[0]
        enum = eparts[1] if len(eparts) > 1 and eparts[1].isdigit() else ""
        # Fuzzy base match + exact unit number (e.g. "senter 2" -> "cinder 2"), excluding friendly callsigns
        if enum and len(base) >= 4:
            for idx in range(len(norm_tokens) - 1):
                cand = norm_tokens[idx]
                if norm_tokens[idx + 1] == enum and len(cand) >= 4 and cand not in CALLSIGN_WORDS:
                    if difflib.SequenceMatcher(None, cand, base).ratio() >= 0.65:
                        best_fuzzy = best_fuzzy or enemy
                        break
        if len(base) >= 4 and re.search(rf"\b{re.escape(base)}\b", norm_text):
            best_prefix = best_prefix or enemy

    hit = best_exact or best_fuzzy or best_prefix
    if not hit:
        return "", 0, ""
    raw_g = str(hit.get("grid6" if prefer_pinpoint else "grid4") or hit.get("grid4") or "")
    digits = re.sub(r"\D+", "", raw_g)
    if len(digits) == 6:
        return digits, 5, str(hit.get("callsign", ""))
    if len(digits) == 4:
        return digits, 50, str(hit.get("callsign", ""))
    return "", 0, ""


def _normalize_digits_in_phrase(cleaned: str) -> str:
    toks = []
    for tok in cleaned.split():
        if tok == "for" and toks and toks[-1] in TASK_FORCE_NAME_WORDS:
            toks.append("4")
        elif tok == "to" and toks and toks[-1] in TASK_FORCE_NAME_WORDS:
            toks.append("2")
        else:
            toks.append(SINGLE_DIGITS.get(tok, tok))
    return " ".join(toks)


def _extract_all_unit_callsigns(cleaned: str) -> list[str]:
    """Extract every friendly unit callsign mentioned in a 'combine X and Y as Delta 4' order."""
    norm = _normalize_digits_in_phrase(cleaned)
    norm = re.sub(r"\bred\s+leg\b", "redleg", norm)
    norm = re.sub(r"\btask\s+force\s+commander\b", "hq 1", norm)
    found: list[str] = []
    pat = re.compile(
        r"\b(hq|command|commander|alpha|alfa|bravo|charlie|longbow|sniper|marksman|redleg|mortar|mortars|rover|humvee|jackal|chalk|armor|tank)"
        r"(?:\s+([1-9]))?\b"
    )
    canon = {
        "hq": "HQ", "command": "HQ", "commander": "HQ",
        "alfa": "ALPHA", "alpha": "ALPHA", "bravo": "BRAVO", "charlie": "CHARLIE",
        "longbow": "LONGBOW", "sniper": "SNIPER", "marksman": "SNIPER",
        "redleg": "REDLEG", "mortar": "MORTAR", "mortars": "MORTAR", "rover": "ROVER",
        "humvee": "HUMVEE", "jackal": "JACKAL", "chalk": "CHALK",
        "armor": "ROVER", "tank": "ROVER",
    }
    for m in pat.finditer(norm):
        base = canon[m.group(1)]
        num = m.group(2)
        cs = f"{base} {num}" if num else base
        if cs not in found:
            found.append(cs)
    return found


def _extract_custom_task_force_name(fragment: str) -> str:
    """Extract a custom Task Force callsign (e.g. 'Delta 4', 'Echo 2', 'Dagger 1') from a clause."""
    norm = _normalize_digits_in_phrase(_clean_text(fragment))
    words_pat = "|".join(TASK_FORCE_NAME_WORDS)
    m = re.search(rf"\b({words_pat})(?:\s+([1-9]))?\b", norm)
    if m:
        return f"{m.group(1).upper()} {m.group(2)}" if m.group(2) else m.group(1).upper()
    # Allow arbitrary callsign token after 'as' / 'callsign' / 'named' / 'to'
    m2 = re.search(r"\b([a-z]{3,12})(?:\s+([1-9]))?\b", norm)
    if m2 and m2.group(1) not in ("group", "slot", "unit", "squad", "task", "force", "formation", "over", "out"):
        return f"{m2.group(1).upper()} {m2.group(2)}" if m2.group(2) else m2.group(1).upper()
    return ""


def find_addressed_task_force(transcript: str, state: dict | None) -> dict | None:
    """Return the active UE5 task_force dict if transcript explicitly addresses its callsign or group slot."""
    if not state or not isinstance(state.get("task_forces"), list):
        return None
    norm = _normalize_digits_in_phrase(_clean_text(transcript))
    if not norm:
        return None
    # Explicit "group 1" .. "group 9"
    mg = re.search(r"\b(?:group|task\s+force)\s+([1-9])\b", norm)
    if mg:
        slot_num = int(mg.group(1))
        for tf in state["task_forces"]:
            if isinstance(tf, dict) and int(tf.get("slot", 0)) == slot_num:
                return tf
    tokens = norm.split()
    for tf in state["task_forces"]:
        if not isinstance(tf, dict):
            continue
        cs = _clean_text(str(tf.get("callsign", "")))
        if not cs:
            continue
        if re.search(rf"\b{re.escape(cs)}\b", norm):
            return tf
        parts = cs.split()
        base = parts[0]
        num = parts[1] if len(parts) > 1 and parts[1].isdigit() else ""
        if num and len(base) >= 4:
            for idx in range(len(tokens) - 1):
                if tokens[idx + 1] == num and difflib.SequenceMatcher(None, tokens[idx], base).ratio() >= 0.72:
                    return tf
    return None


def _extract_ot_correction(cleaned: str) -> tuple[int, int]:
    """Extract Observer-Target (OT) artillery corrections in increments of 100: Left/Right & Add/Drop.

    Returns (shift_right_100, shift_add_100) where each 100 = 1 minor 6-digit grid (5m) along the OT axes.
    """
    tokens = cleaned.split()
    shift_right = 0
    shift_add = 0
    n = len(tokens)
    i = 0
    while i < n:
        tok = tokens[i]
        if tok in ("left", "right", "add", "drop"):
            # Parse magnitude immediately following direction ("100", "one hundred", "a hundred", "two hundred", "3 0 0")
            val = 0
            j = i + 1
            if j < n:
                nxt = tokens[j]
                if nxt.isdigit():
                    val = int(nxt)
                    j += 1
                    if j < n and tokens[j] == "hundred":
                        val *= 100
                        j += 1
                    elif val < 10 and j + 1 < n and tokens[j] in ("0", "oh", "zero") and tokens[j + 1] in ("0", "oh", "zero"):
                        val *= 100
                        j += 2
                elif nxt in ("a", "an") and j + 1 < n and tokens[j + 1] == "hundred":
                    val = 100
                    j += 2
                elif nxt == "hundred":
                    val = 100
                    j += 1
                elif nxt in SINGLE_DIGITS:
                    d = int(SINGLE_DIGITS[nxt])
                    j += 1
                    if j < n and tokens[j] == "hundred":
                        val = d * 100
                        j += 1
                    elif d > 0 and j + 1 < n and tokens[j] in ("0", "oh", "zero") and tokens[j + 1] in ("0", "oh", "zero"):
                        val = d * 100
                        j += 2
                elif nxt in TEENS:
                    d = int(TEENS[nxt])
                    j += 1
                    if j < n and tokens[j] == "hundred":
                        val = d * 100
                        j += 1
            if val > 0:
                snapped = max(100, int(round(val / 100.0)) * 100)
                if tok == "right":
                    shift_right += snapped
                elif tok == "left":
                    shift_right -= snapped
                elif tok == "add":
                    shift_add += snapped
                elif tok == "drop":
                    shift_add -= snapped
                i = j
                continue
        i += 1
    return shift_right, shift_add


def _extract_ammo_type(cleaned: str) -> str:
    """Default artillery shell type is HE (high explosive) unless explicitly specified."""
    if re.search(r"\b(high\s+explosive|h\s*e)\b", cleaned):
        return "HE"
    return "HE"


def parse_voice_order(transcript: str, state: dict | None = None) -> ParsedVoiceOrder:
    """Parse a raw spoken tactical command into a validated ParsedVoiceOrder."""
    raw = transcript.strip()
    cleaned = _clean_text(raw)
    if not cleaned:
        return ParsedVoiceOrder(action="unknown", transcript=raw, error="Empty transmission")

    # 0. Task Force management commands (form / combine / rename / disband)
    norm_full = _normalize_digits_in_phrase(cleaned)
    slot_m = re.search(r"\b(?:group|slot)\s+([1-9])\b", norm_full)
    explicit_slot = int(slot_m.group(1)) if slot_m else 0

    if re.search(r"\b(disband|dissolve|break\s+up|ungroup)\b", norm_full):
        tf_hit = find_addressed_task_force(raw, state)
        tf_name = str(tf_hit.get("callsign", "")) if tf_hit else _extract_custom_task_force_name(norm_full)
        return ParsedVoiceOrder(
            action="disband_task_force",
            callsign=tf_name,
            slot=int(tf_hit.get("slot", 0)) if tf_hit else explicit_slot,
            transcript=raw,
        )

    if re.search(r"\b(combine|group\s+up|attach|form\s+task\s+force|create\s+task\s+force|rename\s+group|rename\s+task\s+force|callsign|designate)\b", norm_full):
        # Split around "as / callsign / named / into / to" to separate member list from new Task Force callsign
        name_split = re.split(r"\b(?:as\s+callsign|as\s+task\s+force|callsign|named|called|into\s+task\s+force|into|as|to)\b", norm_full, maxsplit=1)
        member_part = name_split[0]
        new_name = _extract_custom_task_force_name(name_split[1]) if len(name_split) > 1 else _extract_custom_task_force_name(norm_full)
        members = _extract_all_unit_callsigns(member_part)
        # If the user said "Form task force Delta 4 with Alpha 1 and Mortar 1"
        if not members and len(name_split) == 1:
            with_split = re.split(r"\bwith\b", norm_full, maxsplit=1)
            if len(with_split) == 2:
                new_name = _extract_custom_task_force_name(with_split[0]) or new_name
                members = _extract_all_unit_callsigns(with_split[1])
        if new_name or members or explicit_slot:
            return ParsedVoiceOrder(
                action="form_task_force",
                callsign=new_name,
                slot=explicit_slot,
                members=members,
                transcript=raw,
            )

    # Split at the first grid/coordinate marker so NATO square letters ("alpha bravo") after "grid"
    # are never misread as unit callsigns!
    grid_split = re.split(r"\b(?:grid\s+reference|grid\s+ref|grid|coordinates|coords)\b", cleaned, maxsplit=1)
    pre_grid = grid_split[0].strip()
    grid_part = grid_split[1].strip() if len(grid_split) > 1 else ""

    callsign = _extract_callsign(pre_grid)
    feature = _extract_feature(pre_grid)

    # Extract grid digits: prefer explicit 'grid ...' clause, else look for trailing 4/6-digit numbers
    # after "at / in / near / to / on" (e.g. "move to the treeline at 14 12" or "move to the house at 1412").
    grid_digits = ""
    grid_error = ""
    if grid_part:
        grid_digits, grid_error = _extract_grid_digits(grid_part)
    else:
        for anchor in reversed(list(re.finditer(r"\b(?:at|in|near|to|on)\s+", pre_grid))):
            cand_digits, cand_err = _extract_grid_digits(pre_grid[anchor.end():])
            if cand_digits or cand_err:
                grid_digits, grid_error = cand_digits, cand_err
                break
        if not grid_digits and not grid_error:
            bare_nums = re.findall(r"\b(\d{2,6})\b", pre_grid)
            grid_nums = [n for n in bare_nums if len(n) >= 2]
            if grid_nums:
                joined = "".join(grid_nums[-2:] if len("".join(grid_nums[-2:])) in (4, 6) else grid_nums[-1:])
                if len(joined) in (4, 6):
                    grid_digits = joined

    # 4-digit = 50m Major Grid Square; 6-digit = 5m Minor Grid Square (10x10 inside Major)
    prec = 50 if len(grid_digits) == 4 else (5 if len(grid_digits) == 6 else 0)

    # If no explicit grid was spoken, check for a player-spotted enemy callsign (e.g. "Alpha 1, attack Cinder 2",
    # "Steel Rain, shift fire onto Cinder 3") — clears any spurious 1-digit error from the enemy callsign's own number!
    enemy_target_name = ""
    if not grid_digits and state:
        want_pinpoint = bool(re.search(r"\b(mortar|redleg|red\s+leg|steel\s+rain|artillery|fire\s+mission|barrage|shift|correct|adjust|suppress|smoke|targeted|strike|shell)\b", cleaned))
        eg, ep, ename = _resolve_spotted_enemy_grid(cleaned, state, prefer_pinpoint=want_pinpoint)
        if eg:
            grid_digits, prec, enemy_target_name = eg, ep, ename
            grid_error = ""

    # 1. Streamlined Artillery & Mortar Protocol (BOTH Redleg light mortar AND Steel Rain off-map 155mm!)
    ammo_type = _extract_ammo_type(cleaned)
    shift_right, shift_add = _extract_ot_correction(cleaned)
    has_ot_shift = (shift_right != 0 or shift_add != 0)

    is_mortar_explicit = callsign.startswith("MORTAR") or callsign.startswith("REDLEG") or bool(re.search(r"\b(redleg|red\s+leg|mortar|mortars|tubes)\b", cleaned))
    is_steel_rain_ctx = (
        callsign == "STEEL RAIN"
        or (not is_mortar_explicit and bool(re.search(r"\b(steel\s+rain|heavy\s+artillery|off[\s-]*map\s+artillery|artillery|arty|howitzer|155)\b", cleaned)))
    )
    sr_state = (state or {}).get("offmap_arty") or {}
    rl_state = (state or {}).get("redleg_arty") or {}
    arty_active = bool(sr_state.get("active", False))
    arty_waiting = bool(sr_state.get("awaiting_adjustment", False))
    rl_active = bool(rl_state.get("active", False))
    rl_waiting = bool(rl_state.get("awaiting_adjustment", False))

    # 1a. Check fire / cancel
    if is_steel_rain_ctx and re.search(r"\b(check\s+fire|cancel|cease\s+fire|abort|stop)\b", cleaned):
        return ParsedVoiceOrder(action="artillery_cancel", callsign="STEEL RAIN", transcript=raw)

    # 1b. OT-line corrections in increments of 100 (Left/Right & Add/Drop relative to Observer's OT line!)
    if has_ot_shift:
        if is_mortar_explicit or (not is_steel_rain_ctx and (rl_waiting or (rl_active and not arty_waiting))):
            return ParsedVoiceOrder(
                action="mortar_adjust",
                callsign=callsign or "REDLEG 1",
                ammo=ammo_type,
                shift_right=shift_right,
                shift_add=shift_add,
                transcript=raw,
            )
        return ParsedVoiceOrder(
            action="artillery_adjust",
            callsign="STEEL RAIN",
            ammo=ammo_type,
            shift_right=shift_right,
            shift_add=shift_add,
            transcript=raw,
        )

    # 1c. Proceed with no adjustments after 2 spotting rounds: "[Callsign] Fire for effect"
    if re.search(r"\bfire\s+for\s+effect\b", cleaned) and not grid_digits:
        if is_mortar_explicit or (not is_steel_rain_ctx and (rl_waiting or (rl_active and not arty_waiting))):
            return ParsedVoiceOrder(action="mortar_ffe", callsign=callsign or "REDLEG 1", ammo=ammo_type, transcript=raw)
        if is_steel_rain_ctx or arty_waiting or arty_active:
            return ParsedVoiceOrder(action="artillery_ffe", callsign="STEEL RAIN", ammo=ammo_type, transcript=raw)
        return ParsedVoiceOrder(action="artillery_ffe", callsign="STEEL RAIN", ammo=ammo_type, transcript=raw)

    # 1d. Steel Rain grid-based fire mission OR grid shift
    is_arty_shift_phrase = bool(re.search(
        r"\b(shift\s+fire|shift\s+barrage|shift\s+artillery|shift\s+arty|shift\s+to|shift\s+onto|shift\s+grid|shift\s+target|"
        r"correct\s+(?:the\s+)?(?:next\s+)?(?:artillery\s+)?barrage|correct\s+(?:the\s+)?(?:next\s+)?fire|correct\s+to|correct\s+onto|correction|"
        r"adjust\s+(?:the\s+)?(?:next\s+)?(?:artillery\s+)?barrage|adjust\s+fire|move\s+(?:the\s+)?(?:next\s+)?barrage|retarget\s+(?:the\s+)?(?:next\s+)?barrage)\b",
        cleaned,
    ))
    if (is_steel_rain_ctx and (is_arty_shift_phrase or (arty_active and bool(grid_digits)))) or (
        not is_mortar_explicit and arty_active and is_arty_shift_phrase
    ):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign="STEEL RAIN", transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign="STEEL RAIN", transcript=raw, error="Artillery correction requires Left/Right/Add/Drop 100 or a 4-/6-digit grid")
        return ParsedVoiceOrder(action="artillery_adjust", callsign="STEEL RAIN", grid=grid_digits, precision_m=prec, ammo=ammo_type, transcript=raw)
    if is_steel_rain_ctx:
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign="STEEL RAIN", transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign="STEEL RAIN", transcript=raw, error="Steel Rain fire mission requires a 4- or 6-digit grid")
        return ParsedVoiceOrder(action="artillery_fire", callsign="STEEL RAIN", grid=grid_digits, precision_m=prec, ammo=ammo_type, transcript=raw)

    # 2. Organic Light Mortar ("Redleg") deploy / undeploy (no grid needed)
    if re.search(r"\b(undeploy|pack up|pack|tear down|breakdown|break down|stow)\b", cleaned) and is_mortar_explicit:
        return ParsedVoiceOrder(action="mortar_undeploy", callsign=callsign or "REDLEG 1", transcript=raw)
    if re.search(r"\b(deploy|set up|setup|emplace)\b", cleaned) and is_mortar_explicit:
        return ParsedVoiceOrder(action="mortar_deploy", callsign=callsign or "REDLEG 1", transcript=raw)

    # 3. Organic Light Mortar ("Redleg") fire missions (grid required; default HE)
    is_mortar_fire = bool(re.search(r"\b(fire mission|call for fire|barrage|adjust fire|shell|bombard)\b", cleaned)) or (
        is_mortar_explicit and bool(re.search(r"\b(area fire|targeted|fire on|strike|hit)\b", cleaned))
    )
    if is_mortar_fire:
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign or "REDLEG 1", transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign or "REDLEG 1", transcript=raw, error="Redleg fire mission requires a 4- or 6-digit grid")
        action = "mortar_targeted" if re.search(r"\b(targeted|precision|exact|point)\b", cleaned) else "mortar_area"
        return ParsedVoiceOrder(action=action, callsign=callsign or "REDLEG 1", grid=grid_digits, precision_m=prec, ammo=ammo_type, transcript=raw)

    # 3. Phase 3 tactical intents with grid coordinates
    if (
        re.search(r"\b(take and hold|seize and hold|capture and hold|assault and hold|secure and hold|take|seize|secure|capture)\b", pre_grid)
        and not re.search(r"\btake\s+out\b", pre_grid)
    ):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Take and hold requires a 4- or 6-digit grid")
        adv_posture = "aggressive" if re.search(r"\b(assault|seize|aggressive|storm)\b", pre_grid) else "tactical"
        return ParsedVoiceOrder(action="take_and_hold", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, posture=adv_posture, transcript=raw)

    if re.search(r"\b(smoke|pop smoke|throw smoke|smoke screen)\b", pre_grid) and (grid_digits or grid_error or grid_part):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Smoke order requires a 4- or 6-digit grid or spotted target")
        return ParsedVoiceOrder(action="smoke", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, transcript=raw)

    if re.search(r"\b(suppress|suppressive|area fire|lay down fire|fire on)\b", pre_grid):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Suppress order requires a 4- or 6-digit grid")
        return ParsedVoiceOrder(action="suppress", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, transcript=raw)

    if re.search(r"\b(assault|attack move|attack|engage|hit|destroy|eliminate|take out|wipe out|shoot|open fire|clear|charge|push into|push to|push)\b", pre_grid) or enemy_target_name:
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Assault order requires a 4- or 6-digit grid")
        return ParsedVoiceOrder(action="assault", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, posture="aggressive", transcript=raw)

    if re.search(r"\b(bound|bounding|overwatch|flank)\b", pre_grid):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Bound/flank order requires a 4- or 6-digit grid")
        return ParsedVoiceOrder(action="bound", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, posture="tactical", transcript=raw)

    if re.search(r"\b(stealth|sneak|creep|recon|scout)\b", pre_grid) and (grid_digits or grid_error or grid_part):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Recon/stealth move requires a 4- or 6-digit grid")
        return ParsedVoiceOrder(action="stealth_move", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, posture="stealth", transcript=raw)

    if re.search(r"\b(fall back|withdraw|retreat|pull back|disengage)\b", pre_grid):
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if not grid_digits:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error="Withdraw order requires a 4- or 6-digit grid")
        return ParsedVoiceOrder(action="withdraw", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, posture="defensive", transcript=raw)

    # 4. Standard grid movement ("move to grid ...", "move to the treeline at 14 12", or bare "Alpha 1, grid 14 12")
    if re.search(r"\b(move|advance|proceed|relocate|head|go|reposition|deploy|shift|maneuver)\b", pre_grid) or grid_digits or grid_error:
        if grid_error:
            return ParsedVoiceOrder(action="unknown", callsign=callsign, transcript=raw, error=grid_error)
        if grid_digits:
            return ParsedVoiceOrder(action="move", callsign=callsign, grid=grid_digits, precision_m=prec, feature=feature, transcript=raw)

    # 5. Non-grid orders: Hold Position, Halt, Posture switches
    if re.search(r"\b(hold position|hold here|hold ground|dig in|defend here|defend position|stay put)\b", cleaned):
        return ParsedVoiceOrder(action="hold_position", callsign=callsign, posture="defensive", transcript=raw)

    if re.search(r"\b(halt|stop|freeze|stand fast|cease movement|cancel move)\b", cleaned):
        return ParsedVoiceOrder(action="halt", callsign=callsign, transcript=raw)

    for posture in ("defensive", "tactical", "aggressive", "stealth"):
        if re.search(rf"\b{posture}\b", cleaned):
            return ParsedVoiceOrder(action="posture", callsign=callsign, posture=posture, transcript=raw)

    return ParsedVoiceOrder(
        action="unknown",
        callsign=callsign,
        transcript=raw,
        error="No actionable movement, grid reference, or posture recognized",
    )
