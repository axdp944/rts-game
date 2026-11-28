# Riverfront OPFOR infantry squad

The six-person squad adapts the three earlier Taliban wardrobe studies with different fictional faces, fabrics and gear palettes. Three riflemen carry the same wooden-furniture AK-47 prop. The PKM is distinguished by its ammunition box, stock opening and folded bipod. The SVD has a long scoped silhouette, a ventilated wooden fore-end and a compact magazine. The sixth character carries the RPG and an olive canvas pack with three visible spare rounds. The pack layout follows photos 13 and 14. [References and review gallery](../../ReferenceArchive/Riverfront/Taliban-infantry/visual-references.md#six-person-opfor-squad)

Photos 1 to 4 and 11 to 12 informed the fictional wardrobe and color variations. Photos 4 to 10 informed the exterior equipment silhouettes. Photo 9 carries a Matrix Tactical Systems credit and photo 14 carries Alamy image ID `2RM2KA3`. The attachment images served as visual references. The asset textures use procedural finishes and the existing infantry texture library. The skinned body and fictional head bases are adapted from Microsoft Rocketbox. [MIT notice](../../Content/ThirdPartyNotices/Microsoft-Rocketbox.txt)

The [editable Blender scene](../../SourceAssets/Riverfront/TalibanInfantry/Squad/RiverfrontOPFOR_Squad.blend) includes the lineup, the detailed studio rigs and the equipment library. The [GLBs](../../SourceAssets/Riverfront/TalibanInfantry/Squad/) include the lineup, each piece of equipment individually and six runtime skins. The [Unreal importer](../../Tools/import_riverfront_opfor_squad.py) places the assets under `/Game/Riverfront/Infantry/OPFOR`. Riverfront's CINDER and FLINT infantry use the new roster. The existing movement, cover and aim animation drives the imported skin pivots. Weapon behavior uses the existing squad volley effects. The RPG is a carried prop and the pack rounds are fixed to it. An RPG-specific attack, reload and ammunition system would be a separate gameplay change.

The model review covers the full six-person front view, the four exterior equipment profiles, and the back of the RPG carrier. The studio pose uses individual limb and finger controls. The runtime skins simplify the bone layout to match the game's procedural animation and use a fixed hand curl. [Studio lineup](../../ReferenceArchive/Riverfront/Taliban-infantry/reviews/squad-01/squad-lineup.png) · [Equipment profiles](../../ReferenceArchive/Riverfront/Taliban-infantry/reviews/squad-01/equipment-profiles.png) · [RPG pack](../../ReferenceArchive/Riverfront/Taliban-infantry/reviews/squad-01/rpg-carrier-detail.png)

The Win64 Development package loaded Riverfront and showed all six equipment assignments, with three soldiers on each fire team. The combat capture logged return fire from CINDER and FLINT and the scripted defeat of CINDER. The editor target on the review machine requires the .NET Framework SDK. The capture uses the packaged game target. [Packaged game](../../Builds/RiverfrontOpforSquadWin64/Windows/ModernCombatRTS.exe) · [In-game captures](../../ReferenceArchive/Riverfront/Taliban-infantry/visual-references.md#in-game-squad-review)

## Reproduce the model

Run these commands from the repository root with the existing Riverfront infantry studio and Python environments.

```powershell
& Intermediate/HumveeArtPython/Scripts/python.exe Tools/export_riverfront_opfor_outfits.py
& Intermediate/ApacheArtPython/Scripts/python.exe Tools/create_riverfront_opfor_squad.py
& Intermediate/ApacheArtPython/Scripts/python.exe Tools/export_riverfront_opfor_game.py
```

Run `Tools/import_riverfront_opfor_squad.py` with the Unreal Python commandlet, then rebuild and package the game. The packaged capture flags are `-RiverfrontInfantryArtProof -RiverfrontOpforArt -RiverfrontCaptureDir=<absolute-path>`.
