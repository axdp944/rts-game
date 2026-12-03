# M136 AT4 (84 mm Disposable Anti-Tank Launcher) — Model & Integration Notes

## Overview

The **M136 AT4** equips one rifleman (`SoldierIndex 3`, Alpha fireteam rifleman) in each US Infantry squad with a disposable single-shot 84 mm recoilless anti-armor / anti-cover rocket launcher.

- **Stowed on back:** While loaded (`AT4Count > 0`) and not firing, the AT4 launcher tube is slung diagonally across the carrier's rucksack/back while the soldier carries and fires their primary M4A1 carbine normally.
- **Deployed & fired:** When ordered (`T: AT4`), the carrier tucks/slings their M4A1 to the left side, unslings and shoulders the AT4 on the right shoulder (left hand gripping the forward folding handgrip, right hand on the rear firing mechanism), rises to fire standing, kneeling, or cleanly braced above the `120 cm` cover crest (never prone due to backblast), launches an 84 mm fin-stabilized HEAT projectile with a signature massive white rear venturi backblast plume and compact front muzzle smoke puff, then discards the expended tube and returns to their M4A1 carbine.

## References Used

All ten user-supplied reference photographs are archived under [the AT4 visual reference gallery](../../ReferenceArchive/Riverfront/AT4/visual-references.md) and indexed in [ReferenceArchive/Riverfront/manifest.csv](../../ReferenceArchive/Riverfront/manifest.csv).

Key visual choices informed directly by the references:
- **Tube proportions & silhouette** (photos 3, 4, 7, 8): `102 cm` overall length (`-0.505 m` rear venturi lip to `+0.520 m` front muzzle bumper), `8.9 cm` OD matte olive-drab fiberglass smoothbore tube, stepped flared black rubber rear venturi cone (`14.3 cm` rim diameter) and thick black rubber front bumper ring (`11.7 cm` diameter) with dark hollow `8.4 cm` bore.
- **Markings & furniture** (photos 3, 4, 8): Signature bright yellow HEAT ordnance band near the forward third, high-contrast white instructional stencil blocks/stripes along the tube sides, top flip-up iron sight housings (front hood + rear aperture) and firing-rod/safety bar along the top spine, downward folding front handgrip and curved shoulder stop, plus black nylon sling hardware/loops.
- **84 mm HEAT projectile (`SM_US_AT4_Rocket`)** (photos 1, 2, 5, 6, 8, 9): `48 cm` streamlined dart profile with tapered ogive steel/olive warhead body, standoff nose probe, yellow HEAT band, cylindrical motor waist, and 4 deployed canted rear stabilizing fins; spins rapidly in flight (`1600 deg/s`) with a light vapor trail and translucent air-distortion shimmer wake until impact.
- **Directional firing signature & discarded tube** (photos 1, 2, 5, 6, 7, 8, 9, 10): Fiery golden-orange incandescent core + sunlit white-smoke rear venturi backblast cone jetting strictly rearward behind a supersonic neck (keeping the shooter 100% unobscured), compact horizontal forward cool-white muzzle mushroom cloud clearing strictly ahead of the front bumper, and physical ground drop (`ARiverfrontDroppedTube`) where the expended single-use launcher tumbles, bounces once on the grass, and comes to rest beside the shooter as they return to their M4A1.

## Assets & Build Pipeline

- **Generator script:** [Tools/create_riverfront_at4.py](../../Tools/create_riverfront_at4.py) (runs via `Intermediate/ApacheArtPython/Scripts/python.exe`).
- **Source files:** `SourceAssets/Riverfront/AT4/US_AT4.blend`, `SourceAssets/Riverfront/AT4/SM_US_AT4.glb`, `SourceAssets/Riverfront/AT4/SM_US_AT4_Rocket.glb`.
- **Unreal import script:** [Tools/import_riverfront_at4.py](../../Tools/import_riverfront_at4.py) (imports `/Game/Riverfront/Infantry/SM_US_AT4` and `/Game/Riverfront/Infantry/SM_US_AT4_Rocket` via Interchange).
- **Gameplay & animation:** `Source/ModernCombatRTS/RiverfrontCombat.h`, `RiverfrontUnit.h/.cpp`, `RiverfrontSquad.h/.cpp`, `RiverfrontWeaponEffects.h/.cpp`, `RiverfrontGrenadeImpact.h/.cpp`, `RiverfrontEngagement.cpp`, `RiverfrontGame.h/.cpp`, `RiverfrontSandbox.cpp`.

## Reviews & Known Simplifications

- **Studio renders:** [Studio review sheet](../../ReferenceArchive/Riverfront/AT4/studio-reviews/SM_US_AT4_review.png) and [Rocket review](../../ReferenceArchive/Riverfront/AT4/studio-reviews/SM_US_AT4_Rocket_review.png) (Cycles multi-angle inspection).
- **In-game capture:** [us-at4-rocket-launcher-demo.mp4](../../ReferenceArchive/Riverfront/AT4/ingame-reviews/us-at4-rocket-launcher-demo.mp4) (`-RiverfrontSandbox -RiverfrontAT4Proof -RiverfrontFrames`).
- **Intentional simplifications:** The black nylon carry sling is represented with compact rigid loop brackets on the launcher tube (rather than simulated cloth physics) so it reads cleanly when both slung diagonally across the rucksack and shouldered without clipping through the torso or helmet. The physical dropped disposable tube (`ARiverfrontDroppedTube`) uses lightweight kinematic gravity/bounce simulation against the terrain heightfield rather than Chaos rigid-body collision so it never snags nearby squadmates.
- **Follow-up ideas:** Dedicated AT4 recoilless launch audio cue layered with venturi crack; optional squad resupply from logistics trucks / Black Hawk drops to replenish expended AT4 tubes.
