# Tactical Hand Grenades (M67 / RGD-5) — Design Note

## Player Decision & Tradeoff Comparison

**Reference Scenario:** An Allied US Rifle Squad (`ALPHA`, 11 soldiers, carrying `4` M67 frags) faces an OPFOR squad (`CINDER`, 6 soldiers) dug in behind a directional concrete cover wall `20–26 m` away.

| Choice | Who Controls It | Concrete Benefit & Observable Behavior | What the Player Gives Up / Risks | Better Pick When |
| --- | --- | --- | --- | --- |
| **Throw Frag Grenade** (`G` + click ground behind wall) | Player chooses exact ground landing point, timing, and ammo spend. | High-arc lob clears the cover wall (`3.4–6.8 m` apex), bounces twice and rolls during a visible `1.10 s` fuse, then detonates behind cover (`5.5 m` blast radius, `22` base explosive damage). **Bypasses directional cover (`-50%`) and cover-stance (`-32%`) reduction**, inflicts explosive casualties, and suppresses survivors (`4.5 s`, `-35%` fire rate/accuracy). | Must close inside lethal small-arms/RPG range (`8–32 m`); spends scarce finite squad supply (`4` US / `2` OPFOR) and triggers an `8.0 s` cooldown; `~3.15 s` total telegraph (windup + flight + bounce/fuse) lets mobile targets scatter; thrower stops firing for `~1.4 s` and exposes over cover; **danger-close friendly fire** hits any infantry squad inside `5.5 m`. | Enemy infantry are pinned or dug in behind directional cover within `10–32 m`, where frontal rifle volleys lose a `-50%` attrition trade. |
| **Standard Small-Arms Fire** (RMB enemy) | Player selects target; squad fires continuous volleys + automatic M203 on `10–15 s` timer. | Zero frag ammo spent, full 11-soldier firing line stays low behind own cover, effective at full rifle range with no friendly-fire splash risk. | Small-arms damage is halved by directional cover (`-50%`) plus up to `-32%` soldier cover-pose mitigation, dragging the duel into mutual attrition against enemy PKM/SVD/RPG. | Enemies are caught in the open or moving laterally (where a `3.15 s` telegraphed frag misses), or frags must be conserved for hardened cover ahead. |
| **Bounding Overwatch / Flanking** (`B` + click flank) | Player directs parallel fireteam bounds (`Alpha` covers, `Bravo` advances lane-to-lane). | Zero frag ammo spent; dispersion and covering fire cut incoming small-arms (`-40%` to `-65%`) and explosive (`-45%`) damage; eventually flanks behind the wall to negate cover permanently. | Slow (`8–15 s` to turn a flank), cuts instantaneous firepower in half while one fireteam bounds, and requires open flanking lanes free of crossfire or obstacles. | Flanking lanes are open and uncontested, enemies sit beyond `32 m`, or squad frag supply is spent. |

### Failure Modes (When Conditions Go Wrong)

- **Enemy rushes inside min safe range (`< 8 m`):** Frag orders are blocked with a danger-close warning; if a grenade is already mid-flight and the enemy closes toward the thrower, it detonates behind them or catches friendly troops.
- **Enemy moves or bounds during the `~3.15 s` telegraph:** The grenade bounces and detonates on empty grass — finite supply drops by `1` and the `8.0 s` cooldown locks with no damage dealt.
- **Thrower is downed during the `1.05 s` windup:** Throw aborts cleanly before release (ammo is not lost, but momentum is broken without flushing the cover).
- **Friendly squad assaults into the `5.5 m` blast zone:** Friendly fire applies real explosive blast damage, casualties, and suppression with a `"DANGER CLOSE!"` warning.

### Charter Alignment

- **Pillar 2 (*Commitments have opportunity costs*):** Finite per-squad frags (`4` US / `2` OPFOR), `8.0 s` cooldown, close-range approach risk, and thrower firepower pause ensure frags solve specific entrenched-cover problems rather than replacing rifle fire or bounding.
- **Pillar 3 (*Readable at both scales*):** Ground range rings (`8 m` min / `32 m` max), `5.5 m` blast preview, parabolic arc preview over walls, danger-close friendly alert, 3D tumbling/bouncing grenade actor, pulsing `"! FRAG !"` ground fuse ring, and `"SUPPRESSED"` tags keep the entire throw-bounce-detonate window legible from both tactical overview and low camera.

## Key Implementation Parameters

- **Constants:** `Source/ModernCombatRTS/RiverfrontCombat.h`
- **3D Grenade & Blast VFX:** `ARiverfrontHandGrenade` + `ERiverfrontImpactStyle::HandGrenade` in `Source/ModernCombatRTS/RiverfrontGrenadeImpact.h/.cpp`
- **Squad State & Throw-Animation Hook:** `ARiverfrontUnit` in `Source/ModernCombatRTS/RiverfrontUnit.h/.cpp` (`IsSoldierThrowingGrenade(SoldierIndex, Now, OutPhase)`)
- **Targeting UX, AI Usage, Proof Mode (`-RiverfrontFragProof`):** `RiverfrontGame.h/.cpp`, `RiverfrontWeaponEffects.h/.cpp`, `RiverfrontEngagement.cpp`, `RiverfrontSandbox.cpp`
