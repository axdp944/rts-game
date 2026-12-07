# Cover and Concealment 3D Props — Model & Material Notes

## Summary

Six bespoke battlefield cover and concealment 3D static meshes plus two procedural Unreal Engine materials (`M_CamoNet` and `M_SmokePlume`) were built for Riverfront cover/concealment gameplay (`ARiverfrontEnvironment::AddSandboxCover` and `ARiverfrontEnvironment::AddSandboxConcealment`).

All meshes use canonical Riverfront coordinates:
- **Units & up-axis**: metres, Z-up in Blender (exported via glTF 2.0 Y-up convention for UE5 Interchange).
- **Origin**: exact bottom-center `(0, 0, 0)` with verified ground contact `min Z = 0.000 m`.
- **Orientation**: primary length along local `Y` (`+Y` front), width/thickness along local `X`, matching `bNorthSouth = true` cover/concealment placement.
- **Mesh packaging**: each `.glb` is a single joined StaticMesh with outward normals, distortion-free UVs, and packed weathered PBR albedo textures.

## Asset Inventory & Proportions

| Asset | UE Target Path | Overall Bounds (`X × Y × Z`) | Tris | Materials / Remapping | Key Silhouette Features |
| --- | --- | --- | ---: | --- | --- |
| `SM_Wreck_Hilux.glb` | `/Game/Riverfront/CoverProps/SM_Wreck_Hilux` | `2.04 × 5.53 × 1.81 m` (`~5.1 m` body) | 15,276 | 6 packed PBR mats (`M_Hilux_Paint`, `Rust`, `Char`, `Steel`, `Tire`, `GlassShard`) | Hollowed pickup cab with A/B pillars, steering wheel & bench seat; clear cab-to-bed gap; popped hood exposing engine block & slatted Hilux grille; recessed steel wheel rims on deflated tires (`~3°` wreck cant); ajar twisted tailgate; bolted tripod pedestal gun-mount post in bed. |
| `SM_Wreck_T72.glb` | `/Game/Riverfront/CoverProps/SM_Wreck_T72` | `3.65 × 9.14 × 2.55 m` (`~6.6 m` hull) | 17,812 | 4 packed PBR mats (`M_T72_Olive`, `DarkSteel`, `Rust`, `Rubber`) | Low wide hull with sharply sloped glacis & V-splash guard; 6 dished road wheels per side; intact left track + broken right track with transverse grouser ribs spilled forward; rear cooling louvers & twin fuel drums (right drum skewed); low rounded frying-pan cast turret canted off-center (`18°` yaw, `~6°` tilt) with Tucha smoke tubes, blown-open commander hatch, and `125 mm` 2A46 smoothbore gun with bore evacuator drooped at `-14°`. |
| `SM_Wreck_BMP2.glb` | `/Game/Riverfront/CoverProps/SM_Wreck_BMP2` | `3.12 × 7.59 × 2.34 m` (`~6.7 m` hull) | 13,748 | 4 packed PBR mats (`M_BMP2_Olive`, `DarkSteel`, `Rust`, `Rubber`) | Sharp wedge-prowed amphibious boat nose with ribbed glacis & cooling louver; angled side sponsons with firing ports; 6 small road wheels + hydro-skirts; both rear troop-compartment fuel doors blown open showing dark troop bay; low flat-sloped two-man hexagonal turret with long thin `30 mm` 2A42 autocannon, double-baffle muzzle brake, smoke tubes, and roof AT-5 Konkurs launcher. |
| `SM_CamoNet.glb` | `/Game/Riverfront/CoverProps/SM_CamoNet` | `3.92 × 5.96 × 2.41 m` (`~3.44 × 5.64 m` canopy) | 2,700 | `M_CamoNet_Scrim` -> `/Game/Riverfront/CoverProps/M_CamoNet` (+ poles, stakes, guy-ropes) | 4 corner telescopic steel poles (`1.98 m`) + taller center ridge pole (`2.34 m`) + angled ground stakes & taut guy-ropes; single continuous `22 × 30` catenary-draped canopy mesh with wind undulation, scalloped overhanging side skirts (`Z >= 0.88 m` crouch clearance), and tiled `0..4 × 0..3` planar UVs. |
| `SM_DenseBrush.glb` | `/Game/Riverfront/CoverProps/SM_DenseBrush` | `2.39 × 6.03 × 1.47 m` | 12,480 | `M_BrushLeaves` -> `/Game/Riverfront/Foliage/SM_RiverfrontTree/Materials/tree_small_02_leaves`<br>`M_BrushBark` -> `/Game/Riverfront/Foliage/SM_RiverfrontTree/Materials/tree_small_02_trunk` | 11 irregular woody root bases branching into gnarled stems/twigs + 560 criss-crossing leaf-sprig clusters (2,240 arched 3D botanical oval leaf blades). Because `tree_small_02_leaves` is an opaque atlas with a black background around leaf islands, every leaf's UVs are explicitly mapped inside 7 verified opaque green leaf islands of `tree_small_02_leaves_diff_1k.jpg` to avoid any black-card artifacts. |
| `SM_Cornfield.glb` | `/Game/Riverfront/CoverProps/SM_Cornfield` | `4.64 × 6.69 × 2.00 m` (`~1.85 m` crop height) | 20,872 | 5 packed PBR mats (`M_Corn_SoilRidge`, `Stalk`, `Leaf`, `Husk`, `Tassel`) | 4 neat agricultural rows spaced `1.15 m` apart across `X` with clear walkable furrows and soft tapered earth mounds; 60 tall segmented stalks with 6 broad arching/drooping maize leaf blades per stalk, pale-husked mid-height corn ears, and feathery pale-gold tassel crowns. |
| `SM_SandbagEmplacement.glb` | `/Game/Riverfront/CoverProps/SM_SandbagEmplacement` | Irregular 7-course draped parapet (`+X` front, 5-course rear backing, angled `-X` flank wings) | 96,768 | 1024×1024 coarse woven jute burlap PBR (`M_Sandbag_Burlap`, `M_Sandbag_BurlapDark`, `M_Sandbag_BurlapWarm`) | Heightfield-driven organic stacking with variable bag lengths/fullness, saddle/arch drape over lower seams, prominent stitched perimeter seam welts, folded corner ears, occasional end-on header bags, natural rifle-rest dips, and cohesive dusty khaki-grey woven jute weave + normal map (no timber header bar). Informed by archived references [`sandbag_ref_01`](../../ReferenceArchive/Riverfront/CoverProps/references/sandbag_ref_01_irregular_stack.jpg), [`sandbag_ref_02`](../../ReferenceArchive/Riverfront/CoverProps/references/sandbag_ref_02_burlap_weave_seams.jpg), [`sandbag_ref_03`](../../ReferenceArchive/Riverfront/CoverProps/references/sandbag_ref_03_soldiers_firing_emplacement.jpg). Studio review: [`sandbag_emplacement_review_v2.png`](../../ReferenceArchive/Riverfront/CoverProps/studio-reviews/sandbag_emplacement_review_v2.png). |
| `SM_SandbagDamaged.glb` | `/Game/Riverfront/CoverProps/SM_SandbagDamaged` | Partially breached irregular parapet + scorch apron | 21,596 | 1024×1024 woven jute burlap & scorch mats | Center breach with spilled/tumbled bags and intact irregular left/right flanks over ground scorch disc. |
| `SM_SandbagDestroyed.glb` | `/Game/Riverfront/CoverProps/SM_SandbagDestroyed` | Collapsed rubble pile + scorch apron | 10,856 | 1024×1024 woven jute burlap, timber & scorch mats | Scattered slumped sandbags and splintered debris over scorched earth. |

## Procedural UE Materials (`Tools/import_riverfront_cover_props.py`)

Both procedural RGBA textures are synthesized using pure Python stdlib (`math`, `struct`, `zlib`, `random`) so `import_riverfront_cover_props.py` runs inside Unreal's embedded Python with zero third-party dependencies:

1. **`/Game/Riverfront/CoverProps/T_CamoNetScrim`** (`512×512` RGBA, tiled wrap) + **`/Game/Riverfront/CoverProps/M_CamoNet`**:
   - Mottled olive, dark woodland green, arid tan, and bark-brown incised camo scrim over braided diamond mesh twine with **~42–45% open transparent perforations** in the Alpha channel.
   - `BlendMode = BLEND_Masked`, `TwoSided = True`, `OpacityMaskClipValue = 0.45`, `Roughness = 0.88`, Nanite & ISM enabled.
2. **`/Game/Riverfront/Effects/T_SmokePlume`** (`256×256` RGBA, clamped) + **`/Game/Riverfront/Effects/M_SmokePlume`**:
   - Soft Gaussian + FBM billowy cloudy smoke puff with smooth zero-at-border alpha falloff and subtle top-lit volumetric RGB variation.
   - `BlendMode = BLEND_Translucent`, `TwoSided = True`, `VectorParameter "Tint"` default `(0.84, 0.86, 0.84, 1.0)`, `ScalarParameter "Opacity"` default `0.55`, `DepthFade` (`24 cm`), `Roughness = 0.98`, and a `0.24×` subtle `Emissive` ambient lift so smoke plumes never crush to black in shadow.

## Studio Review & Revision Log

Two-angle Cycles studio reviews (Front 3/4 `+X,+Y` and Rear 3/4 `-X,-Y`) were rendered and visually inspected for all six props in [`ReferenceArchive/Riverfront/CoverProps/studio-reviews/`](../../ReferenceArchive/Riverfront/CoverProps/studio-reviews/):

- **Pass 1 -> Pass 2 fixes**:
  - Fixed stale `matrix_world` inside `apply_group_transform()` by updating the Blender view layer before and after rigid group transforms (resolved the stray vertical headache bar on `SM_Wreck_Hilux` and aligned the T-72/BMP-2 turret assemblies and open rear doors).
  - Replaced capped tire cylinders in `add_wheel()` with recessed hollow sidewalls so stamped steel dish rims and dished Soviet road-wheel hubs read cleanly across Hilux, T-72, and BMP-2.
  - Fixed an outer-loop `vy` mutation bug in `SM_CamoNet` that had stretched one corner skirt out to `11.19 m` Y; corrected canopy footprint is `3.92 × 5.96 × 2.41 m` including stakes.
  - Re-routed `SM_Wreck_T72`'s broken right track over the front idler with articulated transverse track grouser ribs so it spills cleanly ahead without wheel clipping.
  - Increased `SM_DenseBrush` density to 560 leaf-sprig clusters (11 root bases) to close a mid-hedgerow gap and add natural low undergrowth.
  - Softened `SM_Cornfield`'s 4 earth mounds with tapered organic ends, added a 6th arching maize leaf blade per stalk, and tuned stalk heights to `~1.85 m`.
  - Refined `T_Soviet_ScorchedOlive` and `T_Hilux_ScorchedPaint` noise octaves for finer painted-steel soot/rust weathering.

## Source & Reproduction Commands

- **Blender generator**: [`Tools/create_riverfront_cover_props.py`](../../Tools/create_riverfront_cover_props.py)
- **Editable scenes & GLBs**: `SourceAssets/Riverfront/CoverProps/*.blend` and `*.glb`
- **Studio review gallery**: [`ReferenceArchive/Riverfront/CoverProps/studio-reviews/cover_props_contact_sheet.png`](../../ReferenceArchive/Riverfront/CoverProps/studio-reviews/cover_props_contact_sheet.png)
- **Unreal import script**: [`Tools/import_riverfront_cover_props.py`](../../Tools/import_riverfront_cover_props.py)

Regenerate all 6 GLBs, `.blend` files, and Cycles studio previews:
```powershell
Intermediate\ApacheArtPython\Scripts\python.exe Tools\create_riverfront_cover_props.py --samples 24
```

Import all 6 StaticMeshes, remap `M_CamoNet` / `SM_RiverfrontTree` materials, and build `M_CamoNet` + `M_SmokePlume` in Unreal Engine:
```powershell
UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_cover_props.py
```
