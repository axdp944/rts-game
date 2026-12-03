# US Army UH-60M/L Black Hawk helicopter art study

Created 2026-11-27 as a standalone 3D art study for visual review before any Unreal Engine import or gameplay integration. No unit behavior, abilities, resource costs, game imports, or balance changes are part of this pass. Any future playable troop-transport and M134 door-gunner integration will require its own unit/ability tradeoff review under the repository instructions.

## Design and visual configuration

The model depicts a standard U.S. Army **UH-60M/L Black Hawk** troop transport finished in matte CARC Olive Drab (`FS 34031`-inspired dark aircraft green) with subdued `UNITED STATES ARMY` tailboom lettering and generic `RF 060` tail markings:

- **Troop-transport cabin**: Both sliding troop doors are fixed in the **open** aft position along their exterior rails, exposing the ribbed cabin floor and two rows of crashworthy olive-drab troop seats inside the main bay.
- **Dual M134 7.62 mm Miniguns**: Mounted in both port and starboard forward gunner windows on articulated window-sill arms and vertical fork pintles. Each gun includes a six-barrel rotating cluster, mid-barrel clamp, cylindrical muzzle flash suppressor, rotor housing, top-mounted electric drive motor, feeder/delinker, twin rear spade grips, cabin ammo box, and flexible feed chute. Named pivots (`PortMinigun_PIVOT`, `PortMinigun_BARREL_PIVOT`, `StarboardMinigun_PIVOT`, `StarboardMinigun_BARREL_PIVOT`) separate traversing/aiming from barrel spin for future animation.
- **Flight crew and door gunners**: Four seated U.S. Army personnel (starboard pilot, port co-pilot, port door gunner, starboard door gunner) reuse the approved Rocketbox-derived US infantry body, four distinct textured faces (`01`, `03`, `05`, `08`), and uniform maps (`SGT` / `SPC`) from [RiverfrontUSInfantryArt.zip](../../Tools/RiverfrontUSInfantryArt.zip), stripped of backpacks and field helmets and fitted with HGU-56/P-style aviation helmets, raised visors, ear seals, boom microphones, and harnesses. Credit: Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT; the [license is included with the Black Hawk source](../../SourceAssets/Riverfront/BlackHawk/Microsoft-Rocketbox.txt).
- **Airframe and rotors**: Low-slung UH-60 fuselage with rounded nose, upper/lower wire-strike cutters, transparent tinted windshields and cockpit/chin glazing, twin T700 engine nacelles with HIRSS exhaust shrouds, four-blade wide-chord swept-tip main rotor with bifilar vibration absorber spider, trailing-arm main landing gear and aft-raked tailwheel, large horizontal stabilator, and a 20-degree canted four-blade tail rotor on the starboard side of the swept vertical tail pylon.

## Source references

Five Wikimedia Commons photographs (four U.S. military public-domain images and one CC BY-SA 3.0 M134 close-up) were archived to guide proportions, door layout, landing gear stance, and M134 window-mount geometry. No reference photograph pixels were used as textures; all airframe and weapon geometry and materials were authored procedurally. See the [reference and review gallery](../../ReferenceArchive/Riverfront/BlackHawk/visual-references.md) and [source metadata](../../ReferenceArchive/Riverfront/BlackHawk/source-research/reference-sources.json) for full URLs and licenses.

## Files and reproduction

- [Editable Blender scene](../../SourceAssets/Riverfront/BlackHawk/UH60_BlackHawk.blend) (includes studio lighting and camera).
- [Portable GLB model](../../SourceAssets/Riverfront/BlackHawk/UH60_BlackHawk.glb) (studio excluded; named root, main rotor, tail rotor, and dual M134 gun/barrel pivots).
- [Model metadata](../../SourceAssets/Riverfront/BlackHawk/model-info.json) and [GLB verification record](../../ReferenceArchive/Riverfront/BlackHawk/studio-reviews/model-verification.json).
- [Airframe and M134 generator](../../Tools/create_riverfront_blackhawk.py), [crew adapter](../../Tools/blackhawk_crew.py), and [review/archive packager](../../Tools/package_riverfront_blackhawk_review.py).

From the repository root in PowerShell (using the existing `Intermediate/ApacheArtPython` environment):

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/create_riverfront_blackhawk.py --fast-review --turntable --frames 72
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_blackhawk_review.py --encode
```

Omit `--fast-review` to render the high-resolution stills with Cycles instead of Eevee.

## Review, limits, and follow-up

The front-quarter, side-profile, rear-quarter, M134 door-gunner close-up, cabin close-up, review sheet, and 72-frame turntable review overall silhouette, CARC olive-drab finish, open troop cabin, crew visibility, tailboom lettering alignment, and M134 door-gunner integration. Automated GLB verification checks binary header/length, embedded buffers, studio exclusion, all seven named pivots, finite world bounds, 4 main blades at mast height, 4 tail blades, 12 M134 barrels (6 per side), and transparent `BLEND` glazing.

Intentional simplifications and follow-up items:
- Representative art study rather than an exact production-block engineering reconstruction; cockpit avionics, transmission linkages, and flexible ammo chutes are simplified for readability at tactical RTS scale.
- Procedural paint noise is present in the `.blend` file; the `.glb` export retains base PBR colors and embedded crew textures without procedural noise nodes.
- Before Unreal integration: consolidate draw calls, bake weathered paint/detail textures, author LODs and collision, add hover/rotor/door-gunner firing animations and audio, and complete the playable troop-transport/minigun tradeoff design review.
