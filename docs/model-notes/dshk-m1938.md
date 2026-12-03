# DShK M1938 AA tripod team

Current game integration: [DSHK 1 and VIPER 1 behavior, import tools and review notes](apache-dshk-game-integration.md). Earlier sections below record the standalone art revisions.

Latest presentation revision: [shadow readability correction and matched game review](dshk-shading.md).

Created 2026-11-27 as the next standalone model after the Apache. The user requested an infantry-crewed adversary with the three-legged mount, prominent bullseye AA sight, moving ammunition belt, strong recoil, grey smoke and ejected brass. No gameplay integration or balance changes are included.

The external model has a rounded M1938-style rotary-feed housing, rectangular receiver, ribbed barrel and lower gas tube, open-sided muzzle brake, ladder/front sights, five concentric AA rings with crosshairs, curved cradle plates, tripod braces and locking collars, wooden spade grips, shoulder supports and a side ammunition can. The [eight supplied references and source notes](../../ReferenceArchive/Riverfront/DShK-M1938/source-research/source-notes.md) record the mixed variants and the commercial-replica reference, plus the independently inspected Small Arms Survey/Royal Armouries identification sheet. The references guide authored exterior geometry; none of their pixels are used as textures.

Both crew directly reuse the **current standard infantry**, as requested during review: the approved textured body, distinct heads/faces, covered helmets, headsets, clothing, equipment and backpacks from [RiverfrontUSInfantryArt.zip](../../Tools/RiverfrontUSInfantryArt.zip). Their actual skinning rigs drive the braced gunner and belt-supporting loader poses. The static export bakes the posed bodies; the editable firing scene retains skinning. Credit: Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT; the [original license](../../SourceAssets/Riverfront/DShK-M1938/Microsoft-Rocketbox.txt), input snapshots and source fingerprints accompany the asset. The earlier low-detail crew blockout is preserved under `Revisions/EarlyCrewBlockout01` and is superseded.

The firing review has two controlled bursts, 20 rounds total. A shared schedule coordinates pronounced rearward/pitch impulses, gunner bracing, one-cartridge belt advances, the growing empty belt, small muzzle flashes, 40 receiver-side smoke puffs, muzzle smoke and 20 tumbling spent cases. The loader supports the belt while it feeds. The full-team camera keeps both crew and the tripod visible; a detail sequence cuts from the feed side to the ejection side between bursts.

[Review gallery and videos](../../ReferenceArchive/Riverfront/DShK-M1938/visual-references.md) include static front/side/quarter views, both firing sides, an eight-second full-team clip and an eight-second detail clip. [Verification](../../ReferenceArchive/Riverfront/DShK-M1938/review-01/model-animation-verification.json) checks crew source meshes, skinned hand/grip alignment, foot placement, sight/leg counts, belt/event counts, recoil, smoke/cases and clean loop endpoints. Packaging verifies the static GLB, embedded standard-infantry textures, media counts/timing, MP4 decoding and source fingerprints. Original images, source PDF, original reused texture maps and useful review artifacts are recorded in the ignored local archive manifest.

- [Static Blender source](../../SourceAssets/Riverfront/DShK-M1938/Revisions/FirstPass01/DShK_M1938.blend) and [static GLB](../../SourceAssets/Riverfront/DShK-M1938/Revisions/FirstPass01/DShK_M1938.glb).
- [Editable firing scene](../../SourceAssets/Riverfront/DShK-M1938/DShK_M1938_Fire01.blend).
- [Model/animation generator](../../Tools/create_riverfront_dshk.py), [standard infantry adapter](../../Tools/dshk_standard_crew.py), [unobstructed weapon renderer](../../Tools/render_riverfront_dshk_weapon.py), and [review/archive packager](../../Tools/package_riverfront_dshk.py).

This is representative game art with authored mechanical/crew motion. It has no functional internal mechanism. Standard infantry appearance is intentionally retained rather than claiming a historical Soviet uniform. Recoil and effects prioritize readability; the preview resets spent cases and belt state for looping. Reloads, historical/faction clothing, production LODs, collision, performance and playable anti-aircraft decisions remain future work.

## Second modeling pass

Revised 2026-11-27 after the user reviewed the first-pass firing scene. The receiver now has a stepped side profile, low stamped cover, reinforcing plates and a narrow belt entry. Smaller wood grips sit ahead of curved shoulder rests. The muzzle device flares toward its front rim. The olive tripod uses slimmer legs, cast hinge details, latches and tapered feet. The three-ring AA sight is about 40% smaller in diameter. The ribbed barrel remains part of the silhouette. [New photographs and source notes](../../ReferenceArchive/Riverfront/DShK-M1938/source-research/revision-02.md)

The loaded belt visibly steps out of the open can and into the receiver, one cartridge position per shot. Each cartridge follows the curve once, with the entry and exit masked by the can and receiver. The loader's hand poses follow the new path. The existing crew rigs, recoil and empty belt ejection carry through to the new firing scene. The animation uses the authored exterior of the gun and an eight-second review loop.

Reviewed matched side views, a clean three-quarter view, the team context clip and the feed and ejection close-ups. The verification record covers grip tracking, planted feet, a measured feed step, empty belt counts, recoil, the static GLB and video decoding. [Model comparison](../../ReferenceArchive/Riverfront/DShK-M1938/review-02/dshk-model-comparison.jpg) · [Firing review](../../ReferenceArchive/Riverfront/DShK-M1938/review-02/dshk-firing-review.mp4) · [Half-speed feed detail](../../ReferenceArchive/Riverfront/DShK-M1938/review-02/dshk-belt-feed-half-speed.mp4) · [Verification](../../ReferenceArchive/Riverfront/DShK-M1938/review-02/model-animation-verification.json)

- Second-pass [Blender base](../../SourceAssets/Riverfront/DShK-M1938/Revisions/SecondPass02/DShK_M1938.blend), [static GLB](../../SourceAssets/Riverfront/DShK-M1938/Revisions/SecondPass02/DShK_M1938.glb), and [editable firing scene](../../SourceAssets/Riverfront/DShK-M1938/DShK_M1938_Fire02.blend).
- First pass [base snapshot](../../SourceAssets/Riverfront/DShK-M1938/Revisions/FirstPass01/) and [original firing scene](../../SourceAssets/Riverfront/DShK-M1938/DShK_M1938_Fire01.blend).

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/create_riverfront_dshk.py --samples
Intermediate/ApacheArtPython/Scripts/python.exe Tools/create_riverfront_dshk.py --render-existing
Intermediate/ApacheArtPython/Scripts/python.exe Tools/render_riverfront_dshk_weapon.py --compare
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_dshk.py
```

## Infantry crew and crouch revision

The current 2026-11-27 scene uses the slate-tunic turban study for the gunner and the woodland pakol study for the loader. The source exporter reuses the wardrobe study's meshes, skin weights and surface shading. Exact input snapshots and the Rocketbox MIT notice accompany the asset. The gunner's tunic waist was tucked and reweighted to follow the crouch. [Crew source notes](../../ReferenceArchive/Riverfront/DShK-M1938/source-research/revision-03.md) · [Infantry model notes](taliban-infantry.md)

The gunner's hips lower about 30 cm as the gun rises, with his shoulders tracking the curved supports and both feet planted. Arm, leg and shoulder alignment were checked throughout the timeline. The loader crouches beside the can with his hands on his thighs. The belt and firing effects use the second modeling pass timing. Reload animation is a later task. [Comparison](../../ReferenceArchive/Riverfront/DShK-M1938/review-03/dshk-crew-crouch-comparison.jpg) · [Firing preview](../../ReferenceArchive/Riverfront/DShK-M1938/review-03/dshk-crew-review.mp4) · [Verification](../../ReferenceArchive/Riverfront/DShK-M1938/review-03/crew-verification.json)

The current [Blender base](../../SourceAssets/Riverfront/DShK-M1938/DShK_M1938.blend), [static GLB](../../SourceAssets/Riverfront/DShK-M1938/DShK_M1938.glb) and [editable firing scene](../../SourceAssets/Riverfront/DShK-M1938/DShK_M1938_Fire03.blend) include the new crew. The [second-pass base](../../SourceAssets/Riverfront/DShK-M1938/Revisions/SecondPass02/) and `DShK_M1938_Fire02.blend` preserve the previous version.

Rebuild the Blender and GLB assets from the archived crew inputs with the commands below. To refresh those inputs from the original wardrobe study, run `Tools/export_riverfront_taliban_crew.py` with the wardrobe studio's Python environment.

```powershell
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_dshk_taliban.py
Intermediate/ApacheArtPython/Scripts/python.exe Tools/review_riverfront_dshk_taliban.py --render-existing
Intermediate/ApacheArtPython/Scripts/python.exe Tools/package_riverfront_dshk_taliban.py
```
