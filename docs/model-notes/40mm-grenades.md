# 40 mm Grenade Projectiles (M406 / M430) & RPG-7 Dispersion Revision Notes

## What Changed & Why

1. **Dedicated Authored 3D 40 mm Grenade Models**
   - Replaced the legacy flat 2D HUD tracer line + yellow dot arc for M203 and Mk 19 grenades with two dedicated 3D projectile meshes modeled from US Army 40×46 mm and 40×53 mm ordnance profiles:
     - **`SM_M406_40mm_Grenade`** (M203 40×46 mm low-velocity HE/HEDP): `7.66 × 4.14 × 4.14 cm` — anodized gold rounded ballistic nose dome, dark steel point-detonating nose fuze tip, yellow HE band, olive-drab skirt body, grooved copper rotating driving band, and machined steel base plug.
     - **`SM_M430_40mm_Grenade`** (Mk 19 40×53 mm high-velocity HEDP): `8.56 × 4.16 × 4.16 cm` — sleeker high-velocity olive ogive, anodized gold M549A1 PIBD nose fuze cap, bright yellow HEDP warhead collar, twin rifled copper driving bands, and tapered boat-tail base.
2. **Realistic Ballistic Arc, Muzzle Puff & Subtle Vapor Trail (Zero Fake Tracer Line)**
   - Both rounds fly along the exact parabolic ballistic arc (`ArcHeightCm = 2160 cm`, matching `ComputeHumveeGunPitch` barrel elevation), aligning smoothly with instantaneous 3D velocity tangent while spinning around their rifling axis (`1850 °/s` M203, `2450 °/s` Mk 19).
   - Rocket flames and exhaust lights are disabled (`FlameMesh` hidden, `ExhaustLight = 0`). Each launch emits a brief, 6-puff low-signature grey-white propellant smoke puff at the muzzle and trails a continuous, wispy pale-silver ballistic vapor/air-wake ribbon (`M_RPGImpact` soft billboard trail).
   - Excluded `ERiverfrontShotKind::Grenade` from the 2D Canvas `DrawLine` + `Glow` arc renderer in `ARiverfrontHUD::DrawShotEffects`.
3. **Graduated Range-Based Soviet RPG-7 (PG-7V) Inaccuracy**
   - Replaced the old flat 85% pinpoint RPG scatter (`0.30–1.65 m` at any range) with a range-graduated Soviet-era dispersion profile (`<= 60 m` dangerous ambush range `1.05–2.65 m` / `28%` erratic `3.0–5.6 m`; `60–140 m` quadratic degradation up to `8.8–11.8 m`; `140–280 m` wide long-range inaccuracy `5.5–24.5 m`; `> 280 m` `11–29.5 m`), elongated `1.38×` along line of fire (range drop / worn iron sights) and `1.08×` laterally (fin weathercocking into crosswind), plus a subtle mid-flight aerodynamic wind-weathercock weave on medium/long-range PG-7V rockets.

## Source Assets, Tools & Engine Paths

- **Authoring script**: `Tools/create_riverfront_grenade_ordnance.py` (run with `Intermediate/ApacheArtPython/Scripts/python.exe`)
- **Import script**: `Tools/import_riverfront_grenade_ordnance.py` (run via `UnrealEditor-Cmd.exe`)
- **Exported GLBs**:
  - `SourceAssets/Riverfront/GrenadeOrdnance/SM_M406_40mm_Grenade.glb`
  - `SourceAssets/Riverfront/GrenadeOrdnance/SM_M430_40mm_Grenade.glb`
- **UE5 Static Meshes**:
  - `/Game/Riverfront/Infantry/SM_M406_40mm_Grenade`
  - `/Game/Riverfront/Infantry/SM_M430_40mm_Grenade`
- **C++ Implementation**:
  - `Source/ModernCombatRTS/RiverfrontRPGRocket.h` / `RiverfrontRPGRocket.cpp` (`Launch40mmGrenade`, parabolic tangent/spin, 6-puff muzzle smoke & vapor trail, PG-7V aerodynamic weave)
  - `Source/ModernCombatRTS/RiverfrontWeaponEffects.cpp` (`LaunchGrenade` 3D 40 mm spawning + graduated RPG-7 dispersion; `DrawShotEffects` removal of 2D HUD tracer arc for 40 mm grenades)

## Review Artifacts & Limitations

- Studio Cycles renders & in-game UE 5.8 captures archived in [GrenadeOrdnance review-01](../../ReferenceArchive/Riverfront/GrenadeOrdnance/review-01/) and indexed in `ReferenceArchive/Riverfront/manifest.csv`.
- **Intentional RTS readability scaling**: Flying 3D 40 mm meshes use a `3.35×` (M406) / `3.55×` (M430) visual scale (~27–29 cm in air) so the spinning projectile silhouette reads clearly at tactical RTS camera distances while keeping real-world proportions in the source asset.
