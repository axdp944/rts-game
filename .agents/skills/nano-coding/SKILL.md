---
name: nano-coding
description: >-
  Lean engineering workflow for ModernCombatRTS — load automatically before editing or refactoring
  Source/ C++ gameplay systems or Tools/ Python scripts. Applies tight blast-radius discipline,
  flat module structure, reuse before abstraction, and exact trust boundaries without token-golf.
---

# Nano Coding

Solve the task with the smallest complete design, flat structure, and minimal data shapes—then stop.

## 1. Before You Write

- **Map blast radius, skip the tour**: Read the request, touched code, and callers. Stop once affected sites (callers, tests, configs, exports) are identified instead of touring unrelated directories.
- **Match mode to context**: On edits or bugfixes in existing `Source/` C++ or `Tools/` Python, preserve established layers, interfaces, and conventions so diffs stay tight (search callers first; fix root causes once in shared code). On new scripts or utilities, design a flat structure up front.
- **Build only requested scope**: Omit unrequested features, options, modes, and speculative hooks. A vague ask gets the smallest working core.
- **One pass, one check, then stop**: Update all affected sites together. Add targeted verification only for new non-trivial logic (branches, loops, parsers, boundaries, or new tools); trivial edits need none. Once green, stop without extra polish passes.

## 2. Reuse Ladder & Zero Single-Caller Ceremony

Take the first option that works: (1) omit unrequested scope, (2) reuse existing repo code, (3) engine or stdlib built-ins (UE `TArray`/`TMap`/gameplay helpers or Python stdlib), (4) installed environment packages without vendoring third-party source, (5) minimal direct code passing only non-default arguments.

Keep values in native form (UE structs/containers; Python dicts, tuples, arrays, or `@dataclass(slots=True)`). Use plain functions and data rather than single-caller classes, wrappers, factories, string registries, or DTO adapters until a second caller appears.

## 3. Flat Structure, Data Tables & Hot Loops

- **Flat topology (`depth <= 1`)**: Start new scripts with 1–3 cohesive files split only at real state, storage/hardware, or optional CLI leaf boundaries (core <- leaves, zero reverse imports).
- **Explicit control spine**: Drive workflows with one readable top-to-bottom flow over one shared data shape and flat config instead of Runner/Hook/Callback/Registry pyramids.
- **Shared variants**: From the second variant on, share common steps once and parameterize the delta. Extract helpers only when `def + calls + imports < repeated code`.
- **One greppable table**: For 3+ items differing only in data, derive dispatch, validation, and schemas from one greppable literal table. Let branches select values or callables, writing the call, raise, write, or return once afterward.
- **Hot inner loops**: Hoist loop-invariant lookups and computations outside the loop, keep iteration flat or vectorized, and reuse preallocated buffers in place where appropriate.

## 4. Precision, Trust Boundaries & Clean Craft

- **Exact semantics**: Use `x is None` / `nullptr` checks when `0`, `0.0`, `""`, `false`, or empty containers are valid; fail loudly on unknown variants; share paired acquire/release paths via one signed delta around zero; snapshot before in-place mutations; update shared caches only after fallible calls succeed.
- **Trust boundaries**: Convert malformed external inputs (files, CLI args, network, text, `NaN`/`Inf`) into clean program errors instead of silent bad math. Escape format delimiters with standard writers. Replace stored files atomically (finish fallible work first, write a temp file, swap via `os.replace`).
- **Clean craft**: Standard readable formatting, greppable names, and no token-golf. Keep static types, licenses, and public/runtime docstrings; limit inline comments to concise 1-line why, units, or safety notes.

---

Adapted from `NVlabs/nanolize` (`nano-skill/SKILL.md`), Apache License 2.0 — see [APACHE-2.0.txt](../APACHE-2.0.txt).
Modifications: changed to task-based automatic loading for Source/ and Tools/ work; adapted guidance for UE5 C++ and Python `Tools/`; removed the 1–2 line reply mandate.
