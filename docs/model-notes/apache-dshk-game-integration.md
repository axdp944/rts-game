# Apache and DShK Riverfront integration

Added 2026-11-27. VIPER 1 is a player-controlled Allied Apache. DSHK 1 is an OPFOR emplacement with the approved turban gunner and crouched pakol loader. The units reuse the approved exterior models, crew, two-window canopy, rearward landing gear, stepped DShK receiver, small ring sight, shoulder rests and Soviet-style tripod. This pass imports the art into Unreal and gives it prototype game behavior.

The 2026-11-28 [shadow readability revision](dshk-shading.md) updates ambient fill and the DShK's runtime steel finish. Its matched captures supplement the original integration review below.

## Decisions in the same encounter

The [charter](../modern-combat-rts-charter-and-plan.md) calls for readable tactical commitments and consequences. The archived [Apache sources](../../ReferenceArchive/Riverfront/Apache/visual-references.md) and [DShK sources](../../ReferenceArchive/Riverfront/DShK-M1938/visual-references.md) establish the helicopter versus crewed emplacement roles and external appearance. All combat values below are authored game balance, not real weapon performance.

| Choice in the riverfront yard | Observable benefit | Commitment and failure | Better situation |
| --- | --- | --- | --- |
| Fly VIPER 1 into attack range | Direct flight crosses the river and ground obstacles; the hull turns toward the target and the chin gun delivers six visual pulses per volley. It deals 24 damage to vehicles and 12 to other targets every two seconds. | The player commits a 120 HP aircraft. DSHK 1 reaches it before its own gun is in range and deals 16 damage per volley; remaining in the lane spends aircraft health. It cannot carry troops. | Quickly engaging an isolated vehicle or reaching a flank after the gun position has been cleared. |
| Send a Rover through the same yard | The armored vehicle has 160 HP and can engage the emplacement from farther away while taking only three damage per DShK volley. | The player commits the ground vehicle and the time needed to route around the yard's obstacles. | Clearing the covered approach before committing the Apache or Black Hawk. |
| Use infantry or mortar support against DSHK 1 | Infantry can approach outside the emplacement's 160-degree forward arc or behind ground cover. Mortar missions can damage the exposed crewed position using the existing observer and ammunition rules. | Infantry must reach a suitable position; mortar support commits an observer, time, and mortar rounds. Unsupported infantry in the lane takes eight damage per volley. | Preserving aircraft health when the gun covers the intended flight route. |
| Fly around or withdraw from the DShK lane | The stationary gun cannot chase the aircraft or fire outside its forward arc. A move order cancels the Apache's queued firing pulses. | The player gives up immediate fire on the current target and spends travel time reaching a new angle. | Disengaging a damaged helicopter or exploiting the gun position's uncovered rear. |

DSHK 1 prioritizes aircraft among eligible guard targets after OPFOR is alerted. It remains in place, has 60 HP, a 42-metre prototype range and a 1.6-second volley interval. VIPER 1 has a 38-metre prototype range and flies at 15 map metres per second. Damage resolves once per volley; the six synchronized visual pulses do not multiply damage.

## Art and animation

- [Exporter](../../Tools/export_riverfront_support_units.py) reads the approved Apache base and second-pass DShK scene, then recreates the approved Taliban crew with the existing crew solver. It leaves the original scenes unchanged.
- [Runtime source GLBs](../../SourceAssets/Riverfront/SupportUnits/) split the hull, rotors, gun, tripod, cradle, loader, cartridge and empty link into assemblies. Provenance is recorded alongside them. [Importer](../../Tools/import_riverfront_support_units.py) writes `/Game/Riverfront/SupportUnits`.
- [Material refresh](../../Tools/refresh_riverfront_support_materials.py) assigns the exported paint factors through shared PBR material instances; this also handles Unreal retaining an earlier material graph on reimport.
- [Runtime behavior](../../Source/ModernCombatRTS/RiverfrontSupportUnits.cpp) animates rotors, hover and flight pitch, gun aim, recoil, incoming ammunition and outgoing empty belt. A bounded pool of sixteen smoke/case pairs supplies world-space muzzle smoke and ejected cases.
- The gunner uses a skeletal mesh and [generated pose samples](../../Source/ModernCombatRTS/RiverfrontDShKPose.inl). Samples cover -8 to 64 degrees of elevation at two-degree intervals, both at rest and full recoil. Runtime interpolation carries through the approved shoulder contact, grip alignment, crouch and planted feet. The loader stays crouched with hands on his thighs.

## Review and limitations

The repeatable game capture is `-RiverfrontSupportUnitsProof -RiverfrontCaptureDir=<directory>`. It inspects both units, moves VIPER 1 into contact, orders reciprocal fire, records their health and elevated crew poses, then retreats using regular orders.

Review captures and build outcomes are recorded in the existing [Apache game gallery](../../ReferenceArchive/Riverfront/Apache/game-integration-01/README.md) and [DShK game gallery](../../ReferenceArchive/Riverfront/DShK-M1938/game-integration-01/README.md), with media checksums in the local archive manifest.

Win64 Development and Editor builds passed. The final packaged run recorded both units firing, 104 Apache HP and 48 DShK HP after first contact, and a surviving retreat to (-55, -25). Five screenshots were inspected with motion blur disabled for review, covering hover, crew, engagement, elevated fire and the Apache gun. The added support assets produced no material usage fallback warnings. The editor game launch used by `Play Riverfront` also completed the same combat and retreat review.

The Apache currently fires its chain gun; rocket pods remain visible exterior art. Reloads, deploy/repack orders, crew casualties, wrecks, rotor audio and final performance/LOD tuning remain future work. Automatic gun audio reuses the existing burst bank at a lower pitch. Aircraft fire uses simplified elevated sightlines, not full three-dimensional building occlusion. Ordinary infantry does not engage the Apache in this prototype; existing Black Hawk small-arms vulnerability is retained. No new training data or external reference media was used.

Unreal uses the authored flat PBR paint colors in place of Blender-only procedural paint noise and wood grain. This avoids white fallback materials during glTF import; crew image textures and wardrobe vertex colors are retained. The Apache cruises above warehouse roof height.

The modular support assemblies use the ordinary static mesh renderer rather than Nanite, including the Apache's translucent canopy sections. Their modest polygon counts suit this prototype; a production asset pass should add explicit LODs and profile larger unit counts.

Elevation and recoil preserve the sampled feet and shoulder contacts. During azimuth traverse the gunner turns with the mount; separate foot repositioning animation for large traverses remains a follow-up.
