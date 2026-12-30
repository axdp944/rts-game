# Sniper Team Equipment & Unit Notes

## Overview

Added two asymmetric 2-man sniper team units (`ERiverfrontUnitType::SniperTeam`):

- **US Sniper Team** (`LONGBOW`): 1 Sniper (`M40A5` bolt-action rifle with Leupold Mark 4 scope) + 1 Spotter (`Leupold Mk 4` spotting scope + slung `M4A1 / ACOG`). High single-shot accuracy (`94% -> 80%` across `150..450 m` with live spotter) paired with a slow bolt-action cadence (`4.80 s` interval).
- **Taliban Sniper Team** (`SHADE`): 1 Sniper (`SVD Dragunov` semi-auto rifle, reusing `SM_OPFOR_SVD`) + 1 Spotter (`Military Binoculars` + slung `AK-47`). Significantly lower direct-hit accuracy (`38% -> 18%` across `150..400 m` with live spotter), faster semi-auto cadence (`2.45 s` interval), and heavy suppression on both hits (`+0.38`) and near-misses (`+0.30`).
- **Spotter Close Security & Sniper-Rifle Recovery:** While targets stay beyond `55 m`, spotters keep optics raised and sling their `M4A1` / `AK-47` across their back. If enemies close within `<= 55 m`, the spotter switches to their `M4A1` or `AK-47` for close-range supporting bursts. If the marksman is killed or incapacitated, the surviving spotter recovers the fallen `M40` / `SVD` after `1.25 s` and continues firing at full sniper range (`450 m` / `400 m`), sacrificing the spotter optics bonus (`520 -> 420 m` / `440 -> 320 m` sight, `x0.78` accuracy).

## 3D Assets

Generated headlessly via `Tools/create_riverfront_sniper_equipment.py` (Blender `bpy 5.3.0`, single-mesh GLBs, `0` boundary / `0` non-manifold / `0` zero-area faces) and imported to `/Game/Riverfront/Infantry/` via `Tools/import_riverfront_sniper_equipment.py` (`disable_nanite=True` for auto-LODs):

| Asset | UE5 Path | Dimensions (cm) | Triangles | Materials |
| --- | --- | --- | --- | --- |
| `SM_US_M40.glb` | `/Game/Riverfront/Infantry/SM_US_M40` | `113.3 x 9.6 x 23.1` | `1,776` | `5` (McMillan olive stock, matte gunmetal barrel/scope, dark bolt/rail, rubber buttpad, coated lens) |
| `SM_US_LeupoldScope.glb` | `/Game/Riverfront/Infantry/SM_US_LeupoldScope` | `37.2 x 9.4 x 10.3` | `828` | `4` (coyote-tan armored body, dark rubber focus/eyepiece, rail/tripod mount, emerald lens) |
| `SM_OPFOR_Binoculars.glb` | `/Game/Riverfront/Infantry/SM_OPFOR_Binoculars` | `19.1 x 15.8 x 6.2` | `1,048` | `4` (olive-gunmetal dual barrels, dark eyecups/focus bridge, coated objective lenses) |
| `SM_Sniper_BipodFolded.glb` | `/Game/Riverfront/Infantry/SM_Sniper_BipodFolded` | `23.6 x 7.4 x 3.3` | `368` | `2` (matte steel tubes/springs, rubber feet — stowed when moving) |
| `SM_Sniper_BipodDeployed.glb` | `/Game/Riverfront/Infantry/SM_Sniper_BipodDeployed` | `7.5 x 27.2 x 25.0` | `544` | `3` (splayed telescoping bipod legs + rubber pods — deployed when prone or braced on cover) |
| `SM_Sniper_GhillieHood.glb` | `/Game/Riverfront/Infantry/SM_Sniper_GhillieHood` | `39.3 x 44.3 x 31.9` | `2,900` | `3` biome-tintable (`M_Ghillie_Base`, `M_Ghillie_Scrim`, `M_Ghillie_Foliage`) |
| `SM_Sniper_GhillieCape.glb` | `/Game/Riverfront/Infantry/SM_Sniper_GhillieCape` | `42.6 x 76.8 x 44.3` | `3,228` | `3` biome-tintable (`M_Ghillie_Base`, `M_Ghillie_Scrim`, `M_Ghillie_Foliage`) |
| `SM_Sniper_RifleScrim.glb` | `/Game/Riverfront/Infantry/SM_Sniper_RifleScrim` | `59.6 x 15.2 x 22.6` | `1,196` | `3` biome-tintable (`M_Ghillie_Base`, `M_Ghillie_Scrim`, `M_Ghillie_Foliage`) |
| `SM_US_ScopeTripodProne.glb` | `/Game/Riverfront/Infantry/SM_US_ScopeTripodProne` | `36.0 x 41.0 x 23.4` | `744` | `3` (low tactical pan-tilt tripod for prone / cover-supported spotting) |
| `SM_US_ScopeTripodKneel.glb` | `/Game/Riverfront/Infantry/SM_US_ScopeTripodKneel` | `63.1 x 72.3 x 75.8` | `928` | `3` (matte-black tactical seated tripod with foam upper leg wraps sized flush to ground for seated US spotter) |

Audio & Voices (`Tools/create_riverfront_sniper_audio.py`, `Tools/create_riverfront_spotter_voices_qwen.py`, imported via `Tools/import_riverfront_sniper_audio.py`):
- **M40A5 Sniper Rifle (`SW_M40Shot01..03`):** `2.75 s` mastered from real 96 kHz `FirearmLib` bolt-action `.30-06` recordings (`Tikka T3` + `Springfield 1917`) with 64-bit minimum-phase biquad EQ and real mid-distance valley echo (`SniperWeaponAttenuation`).
- **SVD Dragunov (`SW_SVDShot01..03`):** `2.55 s` mastered from real 96 kHz `FirearmLib` `Mosin-Nagant 7.62×54mmR` recordings (exact SVD cartridge) with sharper Eastern-bloc bark EQ and real mid-distance ridge echo.
- **US Sniper Team Dialogue (`SW_SniperCall/Reply01..07` + `SW_SpotterRange01..06`, `SW_SpotterMiss01..05`, `SW_SpotterHit01..03`):** Two distinct locked voices in `Tools/RiverfrontAudio/voice_profiles.json` — deep calm USMC Shooter (`us_sniper_team`, Gemini 3.8 TTS) paired with a distinct younger, crisp Spotter (`us_sniper_spotter_qwen`, Qwen3-TTS) who calls range, bearing, wind, mil holds, and real-time post-shot hit/miss mil corrections (`NotifyUSSniperShotResult`).

Studio review sheets (ignored local archive):
- `ReferenceArchive/Riverfront/SniperEquipment/studio-reviews/sniper_equipment_sheet.jpg`
- `ReferenceArchive/Riverfront/SniperEquipment/studio-reviews/sniper_ghillie_bipod_sheet.jpg`

Biome camouflage adaptation:
- `ARiverfrontUnit::ApplySniperBiomeCamo()` dynamically maps all sniper ghillie/foliage slots (and US sniper fatigues) to **Woodland Temperate** (muted olive-moss burlap, weathered khaki scrim, woodland fern foliage) on lush maps and **Arid Afghan** (dusty MultiCam-Arid tan burlap, sun-bleached straw scrim, desert sage foliage) on Afghan Village or Natural Valley Arid—updating live when the player switches biome.

Existing assets reused:
- `SM_OPFOR_SVD` (`/Game/Riverfront/Infantry/OPFOR/SM_OPFOR_SVD`)
- `SK_OPFOR_05` (Marksman body) and `SK_OPFOR_02` (Spotter body)

HUD icons generated and imported via `Tools/build_riverfront_unit_icons.py`:
- `/Game/Riverfront/UI/Icons/T_Icon_US_SniperTeam` (US shield + mil-dot reticle)
- `/Game/Riverfront/UI/Icons/T_Icon_OPFOR_SniperTeam` (OPFOR diamond + PSO-1 chevron reticle)

Studio review sheet (ignored local archive):
- `ReferenceArchive/Riverfront/SniperEquipment/studio-reviews/sniper_equipment_sheet.jpg`

## Tactical Tradeoffs

- **US Sniper Team vs. US Rifle Squad:**
  - *Benefit:* `520 m` spotted sight (`450 m` firing range) and `80–94%` base hit rate punch through cover/concealment to pick off enemy DShK crews, RPG gunners, and opposing snipers beyond rifle range.
  - *Risk / Cost:* Only `2` soldiers (`42 HP`), `4.80 s` bolt-action interval, no AT4 or frags, and losing the spotter drops sight (`520 -> 420 m`) and accuracy (`x0.78`); losing the sniper reduces firepower to `0%`. Easily overrun by rushing squads or flushed by indirect fire.
  - *Best Scenario:* Holding a rooftop or ridge overlooking open approaches `300–450 m` away while Rifle Squads screen the foreground.
- **Taliban Sniper Team vs. OPFOR Rifle Squad:**
  - *Benefit:* `440 m` spotted sight (`400 m` firing range) and heavy per-shot suppression (`+0.30` even on misses, `+0.38` on hits, plus immediate suppression state) pin advancing US infantry squads well outside `275 m` M4A1 range.
  - *Risk / Cost:* Low direct-hit lethality (`18–38%` hit rate, `10` damage) and fragile `2`-man footprint (`30 HP`) mean it rarely wipes a healthy squad alone and loses duels to counter-sniping, mortars, or vehicles.
  - *Best Scenario:* Stalling a US squad's advance across an open compound or valley corridor so OPFOR flanking squads, Technicals, or RPGs can close in.
