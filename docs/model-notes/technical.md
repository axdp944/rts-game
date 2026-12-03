# Taliban Technical (Toyota Hilux + Bed-Mounted DShK 12.7 mm HMG) — Model & Destruction Notes

## Overview

The **Taliban Technical** (`ERiverfrontUnitType::Technical`) is a fast, unarmored OPFOR Toyota Hilux pickup truck fitted with a 360° bed-mounted DShK 12.7 mm heavy machine gun, a visible skeletal **Driver** inside the left-hand-drive cab, and a visible skeletal **Gunner** standing behind the DShK in the pickup bed. It introduces **tiered, physically visible vehicle damage and catastrophic destruction** for unarmored vehicles.

## Modular 3D Assets & Tools

- **Authoring & Render Script**: [Tools/create_riverfront_technical.py](../../Tools/create_riverfront_technical.py) (Blender `bpy` + Cycles studio renders)
- **UE 5.8 Headless Importer**: [Tools/import_riverfront_technical.py](../../Tools/import_riverfront_technical.py) (`0 error(s), 0 warning(s)`)
- **Source Blend & GLBs**: `SourceAssets/Riverfront/Technical/Taliban_Technical.blend` + 9 modular `.glb` files imported under `/Game/Riverfront/Technical/`:
  - `SM_Technical_Body` (12,568 tris): Dusty weathered white Toyota Hilux cab, front fenders, bull-bar, chrome grille, exposed inline-4 engine bay (revealed when hood pops ajar), interior dash/steering wheel/bench seat, pickup bed with rollbar, ammo boxes, and DShK pedestal at `(-1.16, 0, 1.90)` m.
  - `SM_Technical_Hood` (216 tris, hinge pivot `(1.12, 0.0, 1.08)` m): Pops ajar `+13.5°` on engine damage; blasts off during catastrophic kill.
  - `SM_Technical_DoorL` & `SM_Technical_DoorR` (460 tris each, hinge pivots `(1.06, ±0.84, 0.79)` m): Open upper cab windows keep the Driver clearly visible; detach and fly outward on catastrophic kill.
  - `SM_Technical_Tailgate` (324 tris, hinge pivot `(-2.46, 0.0, 0.62)` m): Blasts rearward on catastrophic kill.
  - `SM_Technical_GlassIntact` (432 tris): Assigned UE's translucent `Glass` material in C++ so the Driver is clearly visible through the windshield and rear window.
  - `SM_Technical_GlassBroken` (864 tris): Pale frosted jagged safety-glass shards swapped in when windows shatter.
  - `SM_Technical_Wheel` (2,324 tris, radius `0.39 m`, `FL/FR/RL/RR`): Individually deflatable (`Scale Z = 0.72`, axle drop `-7 cm`) and detachable on catastrophic kill.
  - `SM_Technical_ChassisWreck` (2,036 tris): Scorched, buckled, heat-blistered pickup skeleton swapped in when an AT-4 or cook-off breaks the truck apart.
- **Reused Game Assets**:
  - Bed DShK assembly: `/Game/Riverfront/SupportUnits/SM_DShKYoke`, `SM_DShKCradle`, `SM_DShKGun`, `M_GunSmoke`, `M_GunCase`, and `SW_DShKBurst01`/`02`.
  - Skeletal Crew: `Environment->GetOpforInfantryBody(0)` (Driver) and `Environment->GetOpforInfantryBody(2)` (Gunner), articulated procedurally via `UPoseableMeshComponent` (`RiverfrontTechnical.cpp`).

## Gameplay Implementation & Tiered Destruction

- **Runtime Implementation**: [RiverfrontTechnical.cpp](../../Source/ModernCombatRTS/RiverfrontTechnical.cpp), [RiverfrontUnit.h](../../Source/ModernCombatRTS/RiverfrontUnit.h), [RiverfrontUnit.cpp](../../Source/ModernCombatRTS/RiverfrontUnit.cpp), [RiverfrontGrenadeImpact.h](../../Source/ModernCombatRTS/RiverfrontGrenadeImpact.h), [RiverfrontGrenadeImpact.cpp](../../Source/ModernCombatRTS/RiverfrontGrenadeImpact.cpp), [RiverfrontWeaponEffects.cpp](../../Source/ModernCombatRTS/RiverfrontWeaponEffects.cpp), [RiverfrontSandbox.cpp](../../Source/ModernCombatRTS/RiverfrontSandbox.cpp).
- **Tier 1 — Small Arms (`ERiverfrontDamageClass::SmallArms`)**:
  - Local-space sheet-metal bullet holes (`TechnicalBulletHoles` + bare-steel `TechnicalBulletRims` HISMs locked to `TechnicalChassis`) + metallic spark puffs.
  - Shattering windshield & cab glass (`GlassIntact` -> `GlassBroken` + `ERiverfrontImpactStyle::GlassShatter` particle burst).
  - Individually shootable flat tires (`FL/FR/RL/RR`): visible rubber squash, suspension roll/pitch tilt toward flat corners, and `-22%` speed penalty per flat (immobilized at 3+ flats).
  - Damaged engine (`≤70%` HP): hood pops ajar (`+13.5°`), venting radiator steam and grey-dark engine smoke, cutting top speed another `-35%`.
  - Exposed crew vulnerability at low HP (`GUNNER DOWN` silences the bed DShK; `DRIVER DOWN` stalls movement).
- **Tier 2 — 40 mm Grenade / Frag (`ERiverfrontDamageClass::Explosive40mm`)**:
  - Inflicts heavy explosive damage, shatters cab glass, blows 1–2 intact tires flat, pops the hood, and ignites **active 3D vehicle fires** (flickering orange-yellow flames, dynamic warm point light, thick rising black oil smoke, and `3 HP/s` continuous burn DoT that can trigger a secondary cook-off).
- **Tier 3 — AT-4 / Heavy Anti-Armor (`ERiverfrontDamageClass::HeavyAntiArmor`)**:
  - Triggers immediate **catastrophic breakup**: massive `TechnicalFireball` secondary explosion, swaps body to `SM_Technical_ChassisWreck`, launches **8 physical tumbling 3D debris pieces** (`ARiverfrontVehicleDebris`: Hood, Left Door, Right Door, Tailgate, 3 Wheels, and bed DShK) with smoke trails and ground bounces settling flat on the grass, and **ejects both Driver and Gunner as airborne ragdolls** (ballistic arc, 3D tumble with dynamically flailing limbs, ground bounces, and lifeless sprawl with spreading blood pools around the burning wreck).
- **Player Tradeoffs**: Documented in [docs/design-notes/taliban-technical.md](../design-notes/taliban-technical.md).

## Revision 2 — Sculpted Toyota Pickup, Circular Wheel Arches, Off-Road Tires & Suspension Physics

Based on user review and the newly archived reference photo ([01-toyota-pickup-technical-reference.jpg](../../ReferenceArchive/Riverfront/Technical/references/01-toyota-pickup-technical-reference.jpg)), the Technical underwent a full art and vehicle-dynamics overhaul:

- **Sculpted High-Detail Bodywork & True Circular Wheel-Arch Cutouts**:
  - Replaced boxy slab fenders and bed sides with multi-ring `bmesh`-sculpted curved body panels featuring authentic automotive beltline creases, tucked lower rockers, cab greenhouse tumblehome, crowned hood & roof, raked trapezoid windshield with dual wipers, chrome slatted `TOYOTA` grille (`T_Technical_ToyotaBadge`), twin round chrome headlights with amber corner markers, chrome front bumper with black end-caps, stalk wing mirrors, and a forward-braced A-frame bed DShK mount.
  - Carved true **24-segment circular wheel-arch cutouts** (`R = 0.505 m`) into front fenders and rear bed quarters with flared wheel-well lips, dark curved inner wheel-well liners, and front/rear rubber mud flaps tightly framing the **`R = 0.41 m` off-road tires**.
  - Authored a 1024×1024 world-projected desert two-tone retro livery (`T_Technical_DesertLivery` / `T_Technical_BeigePaint`): sandy desert beige upper body, dusty saddle-brown fender wrap and rocker sills, sweeping 1980s diagonal brown/ochre retro side stripes, and desert dust splatter around the wheel wells.
  - Built high-res `SM_Technical_Wheel` (11,512 tris: revolved bulged sidewall tire carcass, 28 staggered 3D mud-terrain tread lugs, true hollow concave deep-dish steel rim, 6 recessed cooling cutouts, 6 chrome lug nuts, and locking 4x4 hub) plus 4 separate articulated yellow hydraulic shock/coil struts (`SM_Technical_Strut`, 1,448 tris).
- **Gradual Acceleration/Deceleration & 2nd-Order Spring-Damper Suspension**:
  - Replaced instant speed snapping with inertial acceleration (`4.6 m/s²`, reduced when damaged) and look-ahead braking deceleration (`5.2–6.2 m/s²`) plus smooth speed-scaled steering and braking coast-down on stop orders.
  - Detached all 4 unsprung wheel hubs (`TechnicalWheelPivots`) from the sprung chassis (`TechnicalChassis`) so the body floats independently on underdamped 2nd-order spring-damper shocks (`Pitch`, `Roll`, `Heave`): visible **rear squat / nose lift** on launch, **front nose-dive + rebound settle** when braking to a stop, **outward body roll** while cornering, and **recoil rock** when firing 12.7 mm DShK bursts.
  - Each wheel independently tracks terrain elevation and wheelbase-phased off-road field bumps (`±9 cm` vertical travel inside its circular arch) while its yellow `SM_Technical_Strut` dynamically compresses and extends between the chassis shock tower and moving wheel hub.

## Visual Reviews & Iteration Notes

- **Reference Photo**:
  - [01-toyota-pickup-technical-reference.jpg](../../ReferenceArchive/Riverfront/Technical/references/01-toyota-pickup-technical-reference.jpg) — 1980s desert-worn Toyota pickup technical reference.
- **Studio Reviews (Revision 2)**:
  - [Technical_assembled_review.png](../../ReferenceArchive/Riverfront/Technical/studio-reviews/Technical_assembled_review.png) — 3-angle Cycles studio sheet (front-left 3/4 matching reference angle, rear-right 3/4, and close-up of the circular wheel arch & deep-dish 6-lug wheel).
  - [Technical_wreck_review.png](../../ReferenceArchive/Riverfront/Technical/studio-reviews/Technical_wreck_review.png) — matching Revision 2 scorched buckled skeleton.
- **In-Game Verification (`-RiverfrontTechnicalProof -RiverfrontFrames -Benchmark -FPS=20`)**:
  - Confirmed clean UE 5.8 import (`0 error(s)`) after clearing stale Revision 1 material slots and disabling Nanite on translucent glass meshes.
  - Verified across 360 frames (18 s at 20 FPS): crisp desert beige/brown livery from frame 0, gradual acceleration squat, independent 4-wheel travel, braking nose-dive and rebound settle, DShK recoil rock, sheet-metal bullet holes, broken windows, flat tires, smoking popped hood, 40 mm vehicle flames, and AT-4 catastrophic 8-piece breakup with ragdoll crew ejection.
  - Final proof video: [taliban-technical-destruction-demo.mp4](../../ReferenceArchive/Riverfront/Technical/ingame-reviews/taliban-technical-destruction-demo.mp4)
