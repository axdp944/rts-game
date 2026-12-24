# US Infantry Postures & Actions — Design Note

## Purpose and Charter Fit

Infantry combat separates **persistent Postures** (always active until the player changes them) from **lifecycle Actions** (invoked once, executed to completion, cancellation, or Bravo wipe, and then ended cleanly). Both can be active simultaneously — the active Action takes precedence while executing, then hands control back to the squad's selected Posture. Under our product charter (**Fantasy > Challenge > Sensation** and **Pillar 2: Commitments have opportunity costs**), players balance cover preservation, individual tactical angle-seeking, and finite smoke/exposure commitments to break entrenched defenders.

## Player Decision & Same-Scenario Tradeoff Comparison

**Reference Scenario:** An Allied US Rifle Squad (`ALPHA`, 11 soldiers: 6-man `Alpha` + 5-man `Bravo`, carrying `2` M18 smoke canisters) holds a destroyed **T-72 wreck** with **adjacent trees** ~5–12 m along the rear/flank arc and **concrete rubble** ~16 m across an open dirt road to the south-west. OPFOR squad `CINDER 4` holds a **Hilux wreck** and brush ~22 m ahead; an enemy armored vehicle or secondary squad can hold long-range overwatch up the lane.

### Postures (Persistent until changed — `POSTURE` HUD section, hotkey `Y`)

| Posture | Who Controls It | Concrete Benefit & Observable Behavior | What the Player Gives Up / Risks | Best Plausible Game Situation | Failure Mode (When Conditions Go Wrong) |
| --- | --- | --- | --- | --- | --- |
| **Defensive** *(default)* | Player sets Posture (`Y` or HUD button); squad strictly holds assigned cover footprint. | Maximizes cover and concealment over finding an optimal firing solution (`-50%` to `-68%` directional cover, compact medic/perimeter footprint, zero automatic exposure or smoke spend). Rear rank stays prone in defilade; only soldiers with clear LOS fire. | **Firepower stalls** against tall wrecks (`> 1.55 m`) or entrenched enemies behind reciprocal hard cover, handing initiative to OPFOR. | Fixing an enemy while awaiting mortar/CAS/armor support, surviving heavy overwatch (DShK/armor up the road), or conserving casualties and smoke. | OPFOR stays unpinned and uses its own `Flank` / `Frag` / `RPG` AI to attrit or outflank your stationary squad. |
| **Tactical** | Player sets Posture (`Y` or HUD button); squad NCO AI shifts blocked/rear-rank soldiers into sticky local micro-angles (`2.2–13.5 m`). | Breaks stalemates **without spending M18 smoke or crossing open ground**: (1) `1` soldier **mantles onto the T-72/BMP-2 rear engine louvers** (`+1.35 m` / `+1.43 m`), kneeling low behind the cast turret cheek with a level shouldered rifle (`+35%` bypass toward unmitigated enemy low/mid cover); (2) flankers pie along rear/side cover edges strictly behind the cover mid-line (`dot <= -0.35`); (3) blocked soldiers peel to nearby trees/boulders. | **Lighter cover & elevated silhouette:** perched turret-cover shooter loses concealment and suffers `+20%` incoming small arms; tree/edge peelers trade heavy wreck armor for lighter micro-cover and widen the squad footprint. | Local 1-on-1 cover deadlocks where smoke must be conserved and steady angle superiority can suppress or attrit the defender. | A second squad, DShK, or armored vehicle down the lane spots the perched tank-top shooter and inflicts fast casualties outside full hard cover. |

### Actions (One-shot lifecycle — `ACTION` HUD section, hotkey `M`)

| Action | Who Controls It | Concrete Benefit & Observable Behavior | What the Player Gives Up / Risks | Best Plausible Game Situation | Failure Mode (When Conditions Go Wrong) |
| --- | --- | --- | --- | --- | --- |
| **Fire & Maneuver** | Player invokes (`M` or HUD button; click/press again to cancel). Runs alongside `Defensive` or `Tactical` and **takes precedence** until finished, cancelled, or Bravo is wiped out. | **Decisively breaks entrenched enemies**: `Alpha` lays down mandatory suppressive fire regardless of smoke supply; if available, `1` finite M18 smoke canister screens the crossing (`~2.35 s` bloom); `Bravo` (5 men) flanks `9–26 m` to multi-man hard cover (`RubblePile`, walls, wrecks; `0.65×` smoke+suppression crossing/settle boost). Upon arriving at flank cover, **`Bravo` immediately fires a 4.0 s opening heavy-fire burst (`1.45×` bonus damage + heavy suppression pressure)** before the Action ends cleanly and returns to normal fire under the active Posture (keeping `Bravo` split until the next move order). | **Resource & isolation risk:** spends **1 of 2 finite M18 smoke canisters** (creating symmetric `> 10 m` smoke degradation for `Alpha`); separates `Bravo` from `Alpha`'s medic; if **`0` smoke remains**, `Bravo` gets only `Alpha`'s suppression (`0.90×` instead of `0.65×`) and stays exposed to unpinned secondary threats. | Wiping or pinning a stubborn entrenched defender rapidly before reinforcements arrive when the flanking lane is clear of armor/MG overwatch. | Overwatch fire down the road shreds a no-smoke crossing, or `Bravo` is killed before delivering the opening burst (ending the Action immediately and collapsing the split). |

## HUD Layout & Controls

- **Two dedicated sections above the bottom-left Squad Card** (Allied Infantry):
  - **`POSTURE [Y]`**: `Defensive` / `Tactical` (active Posture remains highlighted even while an Action is executing).
  - **`ACTION [M]`**: `Fire & Maneuver` (shows live phase while executing: `M&F: SMOKE... (Cancel)` → `M&F: FLANKING (Cancel)` → `FLANK BURST! (4s)`, then returns cleanly to `Fire & Maneuver`).
  - Hovering any button displays its exact definition tooltip above the bar.
- **Overhead Cues:**
  - `Tactical` posture (unsplit): `ELEVATED PERCH` / `TACTICAL ANGLES`.
  - `Fire & Maneuver`: `ALPHA [SUPPRESSING]` / `ALPHA [BASE OF FIRE]` and `BRAVO [WAIT SMOKE]` / `BRAVO [NO SMOKE — FLANK!]` / `BRAVO [FLANKING]` / `BRAVO [FLANK BURST!]` / `BRAVO [FLANK HOLD]`.
- **Lifecycle & Persistence:** Changing `Defensive` ↔ `Tactical` never cancels an active `Fire & Maneuver` action or collapses a split flank. Moving (`RMB` move/cover/bound) reunites any split fireteam cleanly while keeping the chosen Posture.

## Source Files

- Environment queries (`GetElevatedWreckDeckWorldZ`, `FindLocalAnglePositions`, `FindFlankCoverPosition`): [RiverfrontEnvironment.h](../../Source/ModernCombatRTS/RiverfrontEnvironment.h), [RiverfrontEnvironment.cpp](../../Source/ModernCombatRTS/RiverfrontEnvironment.cpp)
- Per-soldier climb/perch/anti-treadmill state & 2-bone deck IK: [RiverfrontSquad.h](../../Source/ModernCombatRTS/RiverfrontSquad.h), [RiverfrontSquad.cpp](../../Source/ModernCombatRTS/RiverfrontSquad.cpp)
- Posture & `Fire and Maneuver` Action lifecycle (`SetAttackPosture`, `OrderFireAndManeuver`, `CancelFireAndManeuver`, `AdvanceFlankBurst`): [RiverfrontUnit.h](../../Source/ModernCombatRTS/RiverfrontUnit.h), [RiverfrontUnit.cpp](../../Source/ModernCombatRTS/RiverfrontUnit.cpp)
- Bonus-damage opening `FlankBurst`, split enfilade & smoke+suppression crossing math: [RiverfrontEngagement.cpp](../../Source/ModernCombatRTS/RiverfrontEngagement.cpp), [RiverfrontWeaponEffects.cpp](../../Source/ModernCombatRTS/RiverfrontWeaponEffects.cpp)
- Dedicated `POSTURE` / `ACTION` HUD sections, tooltips, `Y`/`M` hotkeys & `-RiverfrontPostureProof`: [RiverfrontGame.h](../../Source/ModernCombatRTS/RiverfrontGame.h), [RiverfrontGame.cpp](../../Source/ModernCombatRTS/RiverfrontGame.cpp)
