# Afghan Valley Village Environment & Architecture Notes

## References
Nine user-supplied Afghanistan valley and village reference photos archived in [`ReferenceArchive/Riverfront/AfghanVillage/references/`](../../ReferenceArchive/Riverfront/AfghanVillage/references/):
- `afghan_ref_01.jpg`, `afghan_ref_02.jpg`, `afghan_ref_09.jpg`: Deep roadside and field-edge irrigation/drainage canals with shallow glistening water, steep dry-mud banks, river cobbles, and rows of slender Afghan poplar trees.
- `afghan_ref_03.jpg`, `afghan_ref_05.jpg`: Rough hand-packed kacha mud-brick and river-stone compound walls with weathered plaster, straw-flecked mud texture, exposed stone footings, and irregular crests.
- `afghan_ref_04.jpg`, `afghan_ref_06.jpg`: Dusty wheel-rutted village lanes, flanking masonry/mud compound walls, roadside rubble, dense green weed/crop patches, and plowed fields.
- `afghan_ref_07.jpg`, `afghan_ref_08.jpg`: High-detail valley village houses on dry-stacked river-stone retaining terraces with rain-streaked mud plaster, recessed wooden doors/shutters, uneven projecting cedar roof vigas, and rocky scrub-dotted mountain slopes.

## Assets & Pipeline
- Generator & UE5.8 import script: [`Tools/build_afghan_village_assets.py`](../../Tools/build_afghan_village_assets.py)
- Imported UE5 assets under `/Game/Riverfront/AfghanVillage/`:
  - `SM_AfghanHouse`: Sculpted kacha mud-brick house with weathered undulating walls, dry-stacked stone terrace footing, recessed timber door/windows, uneven protruding cedar vigas, and PBR mud-plaster / stone / timber textures.
  - `SM_AfghanWallSegment`: 6 m rough mud-brick & river-stone compound wall with irregular weathered crest and rounded corner buttress.
  - `SM_ConcreteCulvert`: Concrete road-crossing drainage culvert pipe with dry-stone headwalls for roadside drains crossing under the dirt road.
  - `SM_AfghanBoulder`: Displaced natural valley/mountain boulder with weathered stone PBR texture.
  - `SM_DryGrassClump`: Alpha-masked multi-blade dry golden/olive grass & scrub tuft replacing cone placeholders.
  - `SM_PoplarTree`: Slender Afghan valley poplar with pale grey-tan bark and airy sparse foliage crown for lining roadside drains and irrigation canals.
- Map integration: [`Source/ModernCombatRTS/RiverfrontEnvironment.cpp`](../../Source/ModernCombatRTS/RiverfrontEnvironment.cpp) (`BuildAfghanVillageTerrain`, `BuildAfghanVillage`, `BuildAfghanVillageVegetation`).

## Review & Verification
- Verified in UE 5.8 (`-RiverfrontVillageProof`) and archived in [`ReferenceArchive/Riverfront/AfghanVillage/ingame-reviews/`](../../ReferenceArchive/Riverfront/AfghanVillage/ingame-reviews/):
  - `village-bridge-qala.png`: Confirms sculpted mud-brick houses (`SM_AfghanHouse`) with river-stone terraces, protruding vigas, recessed wooden doors/shutters, roof ladder, concrete drainage culvert (`SM_ConcreteCulvert`) discharging into the shallow water-filled roadside drain, and compound wall segments (`SM_AfghanWallSegment`).
  - `village-west-approach.png`: Confirms shallow glistening water along both roadside drains, slender alpha-masked Afghan poplar rows (`SM_PoplarTree`), dry grass tufts (`SM_DryGrassClump`), and scattered river-stone boulders (`SM_AfghanBoulder`).
  - `village-mosque-bazaar.png` & `village-overview.png`: Confirms village layout, bazaar stalls, winding stone-textured road, and valley backdrop.
- **Note / Follow-up:** All 5 custom PBR materials (`M_AfghanMudPlaster`, `M_AfghanRiverStone`, `M_AfghanTimber`, `M_DryGrassClump`, `M_PoplarLeaves`) use `used_with_instanced_static_meshes = True`, normal maps, and `MSM_TWO_SIDED_FOLIAGE` with subsurface backlit color on foliage. Future polish can add additional house variants (L-shaped compound rooms, hanging awnings) and muddy wet-bank decals along the ditch waterlines.
