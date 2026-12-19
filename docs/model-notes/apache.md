# Apache helicopter art study

Current game integration: [VIPER 1 and DSHK 1 behavior, import tools and review notes](apache-dshk-game-integration.md). Earlier sections below record the standalone art revisions.

Created 2026-11-27 as a standalone model for visual review. The user requested an Apache model and a preview in Codex; game integration was deferred. No unit behavior, abilities, resource costs, game imports or gameplay changes are part of this work.

The model emphasizes the Apache silhouette at the tactical camera scale described in the [charter](../modern-combat-rts-charter-and-plan.md): a narrow stepped tandem cockpit, broad engine shoulders, stub wings, long tapered tail, wheeled undercarriage and four-blade main rotor. The radar-equipped configuration follows supplied images 3, 6, 7 and 8. Images 1, 2 and 4 informed the optical nose, engine intakes, landing gear and under-chin gun. Image 5 informed the rear silhouette and stabilator. Images 2 and 4 are different resolutions of the same photograph. Image 6 appears to be an illustration/render and was used only as a silhouette reference.

All eight originals, the actual model renders and the turntable are preserved in the [reference and review gallery](../../ReferenceArchive/Riverfront/Apache/visual-references.md). Photographers, original source URLs and reuse licenses were not supplied. No photograph pixels were incorporated into the asset; all geometry and materials were authored procedurally for this project. Generic subdued `RF 064` markings avoid copying a specific photographed aircraft's paint scheme.

## Files and reproduction

- [Editable Blender scene](../../SourceAssets/Riverfront/Apache/AH64_Apache.blend), including the studio camera and lighting.
- [Portable model](../../SourceAssets/Riverfront/Apache/AH64_Apache.glb), with the studio excluded and named root, main rotor, tail rotor and gun pivots.
- [Model generator](../../Tools/create_riverfront_apache.py) and [review/archive packager](../../Tools/package_riverfront_apache_review.py).
- [Tool dependencies](../../Tools/requirements-apache-art.txt) and [model metadata](../../SourceAssets/Riverfront/Apache/model-info.json).

From the repository root in PowerShell:

```powershell
python -m venv Intermediate/ApacheArtPython
Intermediate/ApacheArtPython/Scripts/python.exe -m pip install -r Tools/requirements-apache-art.txt
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_cockpit03.py --turntable
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_cockpit03.py
```

The packager reuses the preserved reference originals on subsequent runs. On first use it accepts `--attachment-root` for the directory containing the eight original attachments. It records byte sizes and SHA-256 checksums in the shared archive manifest. All archived paths are workspace paths, independent of temporary attachments and intermediate frame outputs.

## Review and limits

The front-quarter, side, rear-quarter and cockpit/stores images review silhouette, glazing, weapon mounting, wheel placement and rotor pivots. The animated turntable reviews all sides with deliberately slow rotor motion so blade geometry remains visible. The delivered stills and animation use Eevee for faster iteration; omit `--fast-review` to reproduce stills with Cycles. The animation is an inspection preview rather than a flight simulation.

The exported GLB was checked for a valid binary header and embedded buffers, finite world bounds, four blades at the correct mast height after applying the node hierarchy, and exclusion of studio geometry. [Export verification record](../../ReferenceArchive/Riverfront/Apache/studio-reviews/model-verification.json). The source geometry has approximately 43,000 triangles before export modifiers. Unreal integration and in-game performance have not been tested.

This is a reference-guided art study combining features visible across the supplied references, rather than an exact production-block reconstruction. The rocket pod tube openings, four missiles per outer pylon, single-barrel chain gun, optical heads and scissor tail rotor are modeled for visual readability. Interior cockpit equipment, crew, rivet coverage, transmission mechanics and exhaust internals are simplified. The initial cockpit glazing and later transparent cabin are documented in their dated revisions below. The Blender materials include procedural paint variation; GLB retains the base PBR colors without those procedural surface nodes.

Before game integration, consolidate draw calls, establish LODs and collision, bake paint/detail textures, verify scale and orientation in Unreal, and add production animation and effect sockets. Named pivots prepare for that work but do not constitute an Unreal animation rig. Any future playable unit or loadout requires its own decision/tradeoff design review under the repository instructions.

The cockpit furnishing and clearer glazing added after this initial study are recorded in cockpit revision 03 below. Current geometry counts are recorded in the model metadata.

## Rotor and hover revision 01 — 2026-11-27

The user approved the model and requested the first animation task from the [animation todo list](../plans/apache-animation-todo.md). A separate [editable hover scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_Hover01.blend) adds continuous main and tail rotor rotation, a small vertical hover correction, gentle lateral movement, and a looping turn with up to four degrees of banking and 22 degrees of heading change. The accepted static model and GLB remain the baseline. The mast radar remains attached to the aircraft while the main rotor turns beneath it.

The [animation generator](../../Tools/animate_riverfront_apache.py) reads the approved scene; the [hover review packager](../../Tools/package_riverfront_apache_hover.py) encodes the clips, verifies media, and refreshes the common gallery and manifest. Reproduce with the existing Apache Python environment:

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache.py
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_hover.py
```

Use `--samples` on the animation generator to render three review poses from each camera before a full run. The full run renders 192 frames per camera at 24 fps. The source timeline is 120 Hz so the tail rotor remains well sampled, and shutter blur comes from the actual animated geometry. Both rotor phases and the body pose join at the eight-second loop boundary.

The flight-speed reference is the U.S. Army's [April 2025 Flightfax special edition, page 6](https://safety.army.mil/Portals/0/Documents/ON-DUTY/AVIATION/FLIGHTFAX/Standard/Special/FF-Special-Edition-03-April-2025.pdf), which describes 284 rpm main and approximately 1,341 rpm tail rotor speeds for the AH-64E. The animation rounds those slightly to 285 and 1,350 rpm to close the loop. [Archived source notes](../../ReferenceArchive/Riverfront/Apache/source-research/rotor-animation-sources.md) identify which original supplied photos informed blur and camera framing. Hover motion is authored for visual review and does not simulate helicopter aerodynamics or control response.

Review artifacts are in [hover review 01](../../ReferenceArchive/Riverfront/Apache/hover-review-01/): close and higher tactical-style videos/GIFs, a combined video, pose screenshots, a review sheet and an [animation verification record](../../ReferenceArchive/Riverfront/Apache/hover-review-01/animation-verification.json). Checks cover rotor speed, integer revolutions at the loop seam, body pose continuity, main-wheel ground clearance across the motion, output frame counts and video decoding. The tactical view is a studio camera study; it has not been reviewed in the actual game map. GIF cadence is lower than the MP4.

## Chain-gun revision 01 — 2026-11-27

Following approval of the hover pass, task 2 adds a standalone eight-second gun demonstration on the approved hovering aircraft. The gun acquires a stationary ground marker, tracks it while the aircraft moves, fires a 13-round burst, and returns to rest. The existing yaw pivot now supports separate elevation and recoil pivots, while the azimuth bearing stays attached to the fuselage. The receiver, barrel and muzzle move slightly rearward on each shot; the single barrel remains fixed in roll. A named `ChainGun_MUZZLE` anchor provides the common emission origin for flashes and visible rounds.

Each round, recoil pulse, brief muzzle flash and delayed ground impact derives from one shot schedule. Warm moving streaks expose the firing path, and small sparks, dirt particles and fading dust communicate the hits without covering the ground marker. The close camera emphasizes aiming, muzzle flashes and recoil. The higher camera includes the aircraft, firing path and marker together, supporting the charter's emphasis on readable action at tactical camera distance.

Northrop Grumman's [M230 data sheet, page 2](https://cdn.northropgrumman.com/-/media/wp-content/uploads/M230-30mm-Bushmaster-Chain-Gun.pdf) informs the nominal 625-round-per-minute firing cadence. [Archived source notes and original manufacturer PDF](../../ReferenceArchive/Riverfront/Apache/source-research/chain-gun-animation-sources.md) distinguish source facts from art choices. The original supplied images 1–4 and 6 continue to inform the under-chin mounting and cradle. No supplied image pixels or external effects textures were used directly.

Files and reproduction:

- [Editable gun scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun01.blend), including the existing rotor/hover animation, gun rig, shots and effects.
- [Gun animation generator](../../Tools/animate_riverfront_apache_gun.py) and [review packager](../../Tools/package_riverfront_apache_gun.py).
- [Review media](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-01/) and [event/pose verification record](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-01/gun-animation-verification.json).

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_gun.py --samples
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_gun.py
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_gun.py
```

The samples review rest, initial firing, rounds in flight, impact timing and cease fire. Automated checks cover shot count/cadence, bore alignment with the visible rounds including spread, positive travel time before impact, recoil and return to rest. Media checks cover complete 24 fps sequences, eight-second GIFs, MP4 decoding and checksums. Review captures include both camera distances. Actual gameplay performance and visual readability on the game map remain untested.

Intentional simplifications: the nearby target and slowed visible projectile speed make flight and impact timing observable in the studio. Small recoil displacement, flashes, dust and display streaks are authored effects rather than measured weapon behavior or a ballistics model. The flexible feed chute is a static approximation. The accepted static and hover assets remain available separately. Rockets, weapon audio, production effect sockets, gameplay damage and Unreal integration are outside this revision.

## Chain-gun revision 02: brass and smoke — 2026-11-27

The user requested visible brass spent cases and small grey smoke puffs from both sides of the firing gun. Revision 02 adds one hollow, tapered case with a raised base rim for each shot. A named `ChainGun_CASE_EJECT` anchor follows the receiver/recoil slide. Cases detach at ejection, tumble outward and down, then make a small ground bounce. Named smoke anchors on both receiver sides emit small neutral-grey puffs that drift outward and fade. All additions use the existing burst's shot schedule.

The [new detail view and context review](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-02/) show the receiver closely enough to inspect ejection and both smoke sources, plus the effects on the aircraft as a whole. A labelled quarter-speed detail excerpt uses a shorter shutter to expose the case shapes and tumble. The normal views remain eight seconds; the slow excerpt shows source seconds 2–3.5 over six output seconds. [Verification record](../../ReferenceArchive/Riverfront/Apache/chain-gun-review-02/ejection-verification.json) checks 13 cases, 26 puffs, matching shot timing, falling cases, active effects during firing, and clean loop endpoints. The packager checks complete frame sequences, GIF durations, MP4 decoding and the saved-scene fingerprint.

The existing [manufacturer PDF and source notes](../../ReferenceArchive/Riverfront/Apache/source-research/chain-gun-animation-sources.md) inform the side-ejection origin and nominal case length. The brass finish and bilateral grey smoke follow the user's art direction. Cases are 113 mm long in the source mesh; recoil, ejection velocity, spin, bounce and smoke behavior are authored for this preview. The cases fade out before the loop repeats. They do not accumulate in a persistent simulation. The accepted model, hover pass and firing revision 01 remain available separately.

- [Editable revision 02 scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun02.blend).
- [Case/smoke animation generator](../../Tools/animate_riverfront_apache_gun_ejection.py).
- [Shared gun review packager](../../Tools/package_riverfront_apache_gun.py), with revision 02 selected explicitly.

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_gun_ejection.py --samples
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_gun_ejection.py
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_gun_ejection.py --slow-detail
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_gun.py --revision 02
```

## Base shape correction 02 — 2026-11-27

The user's three new photos prompted two shell corrections. The lower avionics bays now project outward into pronounced shoulders with sloping upper fairings and tapered fronts. The twin engine housings are shorter and broader, with flat side/top areas, rounded corners, and contoured fronts rolling into smaller circular inlet lips. Access panels, seams, latches, exhausts and grab rails follow the revised surfaces. The [new reference notes](../../ReferenceArchive/Riverfront/Apache/source-research/base-shape-corrections-02.md) identify the original attachments and how each informed the change.

The front photograph guides the fairing flare and intake-to-housing proportions; the side view guides fore/aft length; the elevated front view guides the broad rectangular engine section. No reference pixels are used in the asset. These are model proportion corrections rather than calibrated measurements of a specific Apache block. The [matched-camera comparisons and turntable](../../ReferenceArchive/Riverfront/Apache/base-model-review-02/) review the front, three-quarter, side and top silhouettes with the same studio lighting before and after. [Geometry and compatibility verification](../../ReferenceArchive/Riverfront/Apache/base-model-review-02/base-revision-verification.json) records the earlier and revised bounds; [GLB verification](../../ReferenceArchive/Riverfront/Apache/base-model-review-02/model-verification.json) covers the current export.

The [current base Blender scene](../../SourceAssets/Riverfront/Apache/AH64_Apache.blend) and [GLB](../../SourceAssets/Riverfront/Apache/AH64_Apache.glb) contain the corrections. The original approved base scene, GLB and metadata are preserved under [Revisions/Base01](../../SourceAssets/Riverfront/Apache/Revisions/Base01/). The [model generator](../../Tools/create_riverfront_apache.py) now builds the corrected geometry. [The comparison generator](../../Tools/review_riverfront_apache_base02.py) reproduces matched views and the turntable, and [its packager](../../Tools/package_riverfront_apache_base02.py) encodes the review and refreshes the shared media manifest.

[A copied firing scene with the corrected shell](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun03.blend) retains the hover, gun aiming/recoil, 13 spent cases and 26 receiver-smoke puffs. The [shell refresh helper](../../Tools/apache_shell_revision.py) replaces only the affected static parts under the existing root; the gun and ejection generators call it when reading older animation scenes. A firing-pose capture checks that the corrected shell and established rig coexist. Earlier animation scenes remain revision records. Game import, collisions and production LOD/performance work remain future work.

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_base02.py --turntable
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_base02.py
```

## Cockpit and crew correction 03 — 2026-11-27

The user requested three corrections: extend the upper front-facing glass to its frame, replace three side panes with the two-pane Apache layout, and make the glass transparent enough to see both crew members. The [five new supplied references](../../ReferenceArchive/Riverfront/Apache/source-research/cockpit-corrections-03.md), including the additional crew close-up supplied during the work, inform the new pane outlines, center pillar, frame joints and stepped tandem seating.

The canopy now has two side panes per side, an angled rear boundary and a long front pane. Forward glazing shares its edge vertices with the bordering frame, removing the previous painted gap. The solid canopy filler has been replaced with real openings, sills, a rear bulkhead and a front coaming. Lightly tinted glazing exposes the higher rear and lower front crew positions. Generic helmeted crew, visors, microphone booms, flight suits, harnesses, seats and subdued instrument screens make the cabin legible through the glass.

[Matched side/front comparisons, other-side and quarter views, and a cockpit inspection video](../../ReferenceArchive/Riverfront/Apache/cockpit-review-03/) review the corrections. [Verification](../../ReferenceArchive/Riverfront/Apache/cockpit-review-03/cockpit-verification.json) checks two side panes per side, zero gap at the upper windshield's frame midpoint, crew sightlines through the glazing and the stepped seating heights. The packager also checks transparent `BLEND` materials in the GLB, frame counts, duration and video decoding. Crew geometry is stylized, and the glass uses a thin tinted alpha surface for consistent visibility in the studio and GLB rather than optical refraction.

Files and reproduction:

- [Preserved revision 03 base scene](../../SourceAssets/Riverfront/Apache/Revisions/Base03/AH64_Apache.blend) and [GLB](../../SourceAssets/Riverfront/Apache/Revisions/Base03/AH64_Apache.glb).
- [Preserved base revision 02](../../SourceAssets/Riverfront/Apache/Revisions/Base02/), used for the before views.
- [Updated firing scene with cockpit and crew](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun04.blend), retaining the gun rig, cases and receiver smoke.
- [Current model generator](../../Tools/create_riverfront_apache.py), [cockpit reviewer](../../Tools/review_riverfront_apache_cockpit03.py), [review packager](../../Tools/package_riverfront_apache_cockpit03.py) and [animation shell refresh helper](../../Tools/apache_shell_revision.py).

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_cockpit03.py
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_cockpit03.py --turntable
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_cockpit03.py
```

All five original attachments and review media are archived in the existing Apache category with size/checksum records. Crew poses are static inside the aircraft animation. Cockpit controls are representative visual details; crew animation, production LODs and game integration remain future work.

## Crew and window refinement 04 — 2026-11-27

The user's crew close-up showed too much of the rear pilot's lower body in revision 03, an empty gap between the seats, and a missing bend in the front side window's lower edge. Revision 04 lowers the rear pilot, raises the opaque rear sill to hide the lower torso and legs, and fills the inter-seat space with a deep instrument pedestal and two tiers of rear-facing screens. The front side pane now has a long diagonal lower edge, a flatter forward segment and a small front chamfer. The original five cockpit reference images are retained; [refinement source notes](../../ReferenceArchive/Riverfront/Apache/source-research/cockpit-crew-refinement-04.md) identify the choices informed by the crew close-up.

Both crew directly reuse the approved US infantry body, two textured faces and original uniform map from [RiverfrontUSInfantryArt.zip](../../Tools/RiverfrontUSInfantryArt.zip). Backpack and field headgear geometry are removed. The body limbs are posed and baked into seated meshes with their UVs retained. Newly authored flight helmets have raised visor housings, ear seals, microphones and small monocular sights. Original infantry uniforms and equipment intentionally remain; this keeps the existing art identity while dedicated aircrew clothing remains a possible follow-up. Credit: Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT; the [license is included with the Apache source](../../SourceAssets/Riverfront/Apache/Microsoft-Rocketbox.txt). The archive includes byte-identical texture inputs, input hashes and direct-use provenance.

[Matched before/after side, front and quarter views, the opposite side, full aircraft, inspection video and firing-scene capture](../../ReferenceArchive/Riverfront/Apache/cockpit-review-04/) review the actual model. [Verification](../../ReferenceArchive/Riverfront/Apache/cockpit-review-04/cockpit-verification.json) checks the two-pane layout, windshield/frame join, visible helmet sightlines, hidden rear lower torso, angled front lower sill, deep pedestal, crew asset provenance and stepped seated positions. Export checks cover transparent glazing, embedded maps, finite bounds and named pivots. The existing firing rig is sampled before/after refresh at frames 0, 240, 325 and 960; cases and bilateral receiver smoke are retained.

- [Preserved revision 04 Blender base](../../SourceAssets/Riverfront/Apache/Revisions/Base04/AH64_Apache.blend) and [GLB](../../SourceAssets/Riverfront/Apache/Revisions/Base04/AH64_Apache.glb).
- [Previous cockpit revision 03](../../SourceAssets/Riverfront/Apache/Revisions/Base03/), preserved for comparison.
- [Updated combined firing scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun05.blend).
- [Crew adaptation source](../../Tools/apache_flight_crew.py), [model generator](../../Tools/create_riverfront_apache.py), [review generator](../../Tools/review_riverfront_apache_cockpit04.py) and [packager](../../Tools/package_riverfront_apache_cockpit04.py).

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_cockpit04.py --turntable
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_cockpit04.py
```

The cockpit remains a representative art model. Crew poses and instrument controls are static, and the thin alpha glazing does not simulate refraction. Production LODs, performance and game integration remain future work. All review media and reused texture inputs are recorded in the ignored local archive manifest; this index and these revision notes stay in Git.

## Landing gear correction 05 — 2026-11-27

The previous main gear raked forward because its wheels sat ahead of their fuselage mounts. The user's three new airborne photos prompted a rearward-raked arrangement: forward cross-tube pivots carry substantial trailing arms down and aft to outboard wheels, while separate oleo struts connect inboard upper mounts to the lower arms. Tires remain upright. Clevises, exposed pistons, pivot bolts, arm clamps and brake hoses follow the revised geometry. The existing aft-raked tailwheel is retained.

[Reference notes](../../ReferenceArchive/Riverfront/Apache/source-research/landing-gear-correction-05.md) link all three original attachments, the user's description and supplied web links, and the archived US Army TM 1-1520-264-23. Figure 4-1 Sheet 2 (PDF page 214) informs the aft wheel position; Figure 4-25 (PDF page 269) informs the tubular trailing arm; paragraph 4.27.1 (PDF page 272) confirms the shock-to-arm/fuselage attachment arrangement. Photos and diagrams guide geometry only; none of their pixels are used as textures. The other supplied web links are preserved as user reference context rather than treated as validated evidence.

[Matched side/front/quarter views, close detail and inspection animation](../../ReferenceArchive/Riverfront/Apache/landing-gear-review-05/) review the actual asset. [Verification](../../ReferenceArchive/Riverfront/Apache/landing-gear-review-05/gear-verification.json) checks mesh centerlines for rearward rake, outward splay, inboard upper shock mounts, connected arm/strut joints, vertical wheels and symmetry. Cockpit geometry checks are repeated; rotor/gun/ejection transforms and colors are compared before and after refresh at frames 0, 240, 325 and 960. The combined firing scene retains 13 cases and 26 smoke puffs.

- Current [base Blender scene](../../SourceAssets/Riverfront/Apache/AH64_Apache.blend) and [GLB](../../SourceAssets/Riverfront/Apache/AH64_Apache.glb); preserved [before revision 04](../../SourceAssets/Riverfront/Apache/Revisions/Base04/).
- Updated [combined firing scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun06.blend).
- [Model source](../../Tools/create_riverfront_apache.py), [review generator](../../Tools/review_riverfront_apache_gear05.py), [packager](../../Tools/package_riverfront_apache_gear05.py) and [static-part refresh helper](../../Tools/apache_shell_revision.py).

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_gear05.py --samples
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_apache_gear05.py --turntable
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_gear05.py
```

This is a representative airborne gear pose. Tire size/height retain the established preview clearance. Exact engineering dimensions, working suspension, kneeling and a parked nose-high pose are not modeled in this revision. Original references and review media are archived with size/SHA-256 records. Production LODs, collision and game integration remain future work.

## Rocket animation 01 - 2026-11-27

The next animation task adds a four-rocket alternating ripple on the approved revision 05 aircraft. Each launch uses one of 38 named tube origins and releases into world space along that tube's bore. The fixed pods follow an authored nose-down attack attitude. Individual rocket bodies emerge from the tubes, unfold their fins after the tail clears, and carry small luminous exhaust flames. Brief ignition flashes and rear pod puffs give way to drifting light-grey trails. Impacts on an empty marked pad produce short flashes, grey-brown dust and debris.

[Reference and timing notes](../../ReferenceArchive/Riverfront/Apache/source-research/rocket-animation-sources-01.md) credit the official GD-OTS Hydra 70 page/brochure and reuse the existing supplied firing images as visual cues. No reference pixels are used in the rocket geometry. The 400 ms alternating schedule, generic rocket dimensions, short range, slowed display acceleration and effect sizes are authored for readability; this is not real ballistics or a production-block reconstruction. The original manufacturer's brochure was read online; a local download was rejected with HTTP 403, and its URL/pages remain in the source notes.

[Close and tactical review media](../../ReferenceArchive/Riverfront/Apache/rocket-review-01/) show tube exit/exhaust and the complete flight/impact sequence. [Verification](../../ReferenceArchive/Riverfront/Apache/rocket-review-01/rocket-verification.json) checks 38 tube origins, four distinct alternating launches, bore-aligned flight, positive travel time before impact, folded/deployed fin timing, clean effect endpoints, hover loop continuity and gear clearance. The media packager checks full frame sequences, GIF timing, MP4 decoding and saved scene/base fingerprints.

- [Editable rocket scene](../../SourceAssets/Riverfront/Apache/AH64_Apache_Rockets01.blend).
- [Rocket generator](../../Tools/animate_riverfront_apache_rockets.py) and [review packager](../../Tools/package_riverfront_apache_rockets.py).
- [Existing rotor source](../../SourceAssets/Riverfront/Apache/AH64_Apache_Hover01.blend) is refreshed with the accepted shell, crew and gear when building this separate scene. The base model and earlier gun/ejection scenes remain available.

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_rockets.py --samples
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_rockets.py --render-existing
Intermediate/ApacheArtPython/Scripts/python.exe Tools/animate_riverfront_apache_rockets.py --detail-only
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_apache_rockets.py
```

The preview has no gameplay damage or Unreal import. Combined gun/rocket review, audio, production sockets, collisions and LOD/performance work remain future tasks. Original references and new review media are recorded in the ignored local archive manifest, linked from the model reference index.

## Dedicated AGM-114 Hellfire, Hydra-70 2.75" Rocket & IR Countermeasure Flares — 2026-12-19

Replaced placeholder AT-4 rocket reuse on AH-64 aerial ordnance with two dedicated Blender-authored 3D StaticMeshes and added precautionary M206/MJU-7 IR countermeasure flares:

- **`SM_AGM114_Hellfire`** (`/Game/Riverfront/SupportUnits/SM_AGM114_Hellfire`): 1.63 m × 0.178 m matte-black body, optical gold/amber hemispherical laser seeker dome + bronze collar, yellow HE warhead band, brown rocket motor band, 4 nose strakes, 4 long cruciform wings, 4 tail fins, and glowing recessed titanium nozzle.
- **`SM_Hydra70_Rocket`** (`/Game/Riverfront/SupportUnits/SM_Hydra70_Rocket`): 1.38 m × 0.070 m pointed steel M423 fuze, olive-drab M151 warhead with yellow HE band, brushed aluminum Mk 66 motor tube, and 3 deployed tail stabilizer fins.
- **Propulsion & Pylon Blast**: Both weapons fire purely in 3D via `ARiverfrontRPGRocket::LaunchHellfire` / `LaunchHydra` with sustained streaming motor flames, dense billowing 3D exhaust smoke plumes, and fiery front-and-rear stub-wing pylon/pod blasts (flat 2D HUD line overlays removed).
- **Precautionary IR Flares**: `ARiverfrontCountermeasureFlare` (`RiverfrontFlare.h/.cpp`) dispensed from port/starboard tail-boom ejectors (`SW_FlarePop01/02`) during nose-up climb-out and egress with ballistic drag arcs, incandescent magnesium cores, and lingering white smoke ribbons (ready for future MANPADS/SAM threats).
- **Source, Import & Archive**: Authored via [create_riverfront_apache_ordnance.py](../../Tools/create_riverfront_apache_ordnance.py), imported via [import_riverfront_apache_ordnance.py](../../Tools/import_riverfront_apache_ordnance.py), GLBs saved under `SourceAssets/Riverfront/ApacheOrdnance/`, and studio + in-game review stills archived in [Ordnance & flare review 01](../../ReferenceArchive/Riverfront/Apache/ordnance-review-01/). Procedural PBR geometry authored from standard AGM-114K/R and Hydra-70 Mk 66/M151 dimensions; no external photograph pixels incorporated.
