# Blender 3D Pipeline Reference

Structured workflow for building, cleaning, rigging, animating, verifying, and exporting game-ready 3D assets in headless Blender (`bpy`, `--python-exit-code 1`) for Unreal Engine 5 on Windows. Keep every stage as a re-runnable Python script so edits regenerate cleanly.

## 1. Pick the Route by Object Type

Use code for anything measurable with a ruler, and a multiview generator for organic forms that would otherwise require sculpting:

- **Blender Python (`bmesh`)**: Weapons, vehicles, equipment props, fortifications, and buildings/structures. Exact dimensions, low triangle counts, and numerically editable parts.
- **Multiview image-to-3D (characters and creatures)**:
  - **Local GPU**: `Hunyuan3D 2.0` (`Hunyuan3D-2-WinPortable` local server on port `8080`; 16 GB VRAM official, portable build runs on 8 GB with softer detail, fused hands, and a 40k-face cap). Note: license excludes the EU, UK, and South Korea.
  - **Paid API**: Tripo multiview generation (bare mesh + PBR texture only—skip paid retopology and auto-rigging).
- **One shared Blender exit path**: All cleanup, retopology/LOD baking, rigging, weighting, animation, QA, and FBX/GLB export run free in Blender.

## 2. Hard-Surface Props & Buildings in Code

1. **Measurable reference views**: Use flat **orthographic** side, front, and top views on a plain background with flat colors and no perspective or shadows. Split multi-view sheets into separate files before measuring.
2. **Author `parts.json` before modeling**: Record every part's start/end along length (cm), height, width, color, and attachment parent. Verify the JSON first—fixing a wrong number here costs one line instead of a rebuild.
3. **Lock invariants & build one part at a time**: Fix units (meters), origin (base center), forward axis, triangle budget, material count, bevel size, and matched orthographic render check up front. Build one part per focused pass (contour trace from thresholded ortho silhouette → simplify → extrude → bevel), comparing side-by-side against the reference with a cap of ~3 fix rounds per part so context stays lean.
4. **Zero-gap assembly check before export**: Load all parts together and print:
   - Attachment gap per part to its parent (must be `0`—no floating parts)
   - Total triangle count vs. budget
   - Overall bounding dimensions vs. `parts.json`
   Review front, side, and 3/4 views in one contact sheet before exporting FBX/GLB with modifiers applied.
5. **Parametric generators for buildings**: Build structures and street/village variants via parameterized Python generators (width, depth, floors, roof, openings, seed) rather than image-to-3D, which distorts elongated footprints and produces noisy textures.

## 3. Character & Organic Mesh Cleanup

1. **Turnaround sheet rules**: Use orthographic front, right-side, and back views at matching height in **A-pose** (arms away from torso, legs apart) with **empty hands**—held gear melts into hands and should be modeled separately. Avoid mirrored left/right views so asymmetric straps and gear stay on the right side.
2. **Exact multiview slots**: Split into separate files (`view_front.png`, `view_right.png`, `view_back.png`) and place each in its matching generator slot (`front`, `left`, `back`, `right`). Verify front vs. back renders immediately after generation.
3. **Scripted Blender cleanup before any bone**:
   - Align forward axis (note: Tripo GLBs arrive facing `+X`), place feet at `Z = 0`, scale to exact target height (m), and **apply all transforms**.
   - **Merge vertices by distance** and print loose-part count (duplicated seam vertices tear open under skin weights).
   - Recalculate normals and report flipped faces, holes, and zero-length normals.
   - Decimate a copy to target hero budget (preserving UVs) and bake base color + normal map from the high-res original.
   - Generate a **low-poly distant/crowd LOD** copy alongside the hero mesh so large RTS squads/crowds stay within real-time frame budgets.

## 4. Part-Tagged Rigging & Rule-Based Weights

Generated meshes arrive as one fused shell (garments welded to limbs), so naive automatic weights pull torsos and gear when arms raise.

1. **Split the shell into tagged parts**: Tag every face (`head`, `torso`, `arm L/R`, `hand L/R`, `leg L/R`, plus rigid gear/cloth such as `vest`, `pack`, `pouch`, `helmet`, `coat`, `scarf`, `belt`) using **both texture color and body position** (position prevents dark patches from being mis-tagged). Split edges where parts merely touch, and verify with a flat color-coded front/back render.
2. **Read joints off a 5 cm orthographic grid**: Render front and side orthographic views with a labeled 5 cm grid, record `hips`, `spine`, `chest`, `neck`, `head`, `shoulders`, `elbows`, `wrists`, `knees`, `ankles`, and `toes` in `joints.json` (meters), plot the dots back onto the renders, and inspect **before** creating bones.
3. **Rule-based weight overrides**:
   - Build the armature from `joints.json` using consistent engine-friendly bone naming (e.g., Mixamo convention). Add dedicated child bones under `Hips` for long hanging cloth (front/back flaps, capes, coats).
   - Bind with automatic weights. If holes break binding, bind a voxel-remeshed proxy copy and transfer weights back to the real mesh.
   - Apply scripted overrides:
     - Torso, collar, vests/packs, scarf, and coat = `0` weight on arm bones
     - Hands = `100%` on their hand bone; head/helmet = `100%` on `Head`; belt/pouches = `100%` on `Hips`
     - Lower coat/cape skirt = dedicated cloth bones
     - Limit to **max 4 bones per vertex**, then normalize
   - **Never smooth weights across part boundaries** (smoothing leaks hand/arm weights into coats/gear and creates spikes). Smooth only inside a single part at shoulders, elbows, and knees.
4. **Automated pose stress tests**: Pose arms up `90°`, arms forward `60°`, leg steps, and head turn `60°`. Render front/side into a contact sheet and print the **longest stretched edge ratio vs. rest pose** plus the top 10 worst vertices and their bones. Fix seam vertices and rerun (cap ~3 rounds). Keep extreme shoulder swings near rest pose where generated armpits lack spare geometry.

## 5. Clips, Event Timing & Safe Export

1. **Lock one rest pose and joint limits**: Drive every clip from the armature's single stored rest pose (copied clips from mismatched rest poses twist limbs). Enforce anatomical limits: 1-axis knees/elbows, wrists `<= 60°`, spine `<= 30°` per bone, head `<= 70°` yaw.
2. **Key poses first with IK-planted feet**: Lock ground-contact feet with IK. For combat/action clips, render and verify key poses (guard, wind-up, strike, follow-through) before adding in-betweens.
3. **Numeric clip QA**: Alongside a tiled frame sheet per clip, print:
   - Planted foot slide (cm)
   - Lowest vertex `Z` (must stay at or above floor)
   - Hips height range
   - First-vs-last frame delta on looping clips
4. **Measure event frames programmatically**: For combat, muzzle, melee, or impact cues, compute peak hand/weapon velocity frames directly from the animation data (e.g., exact time and speed of the fastest frame) instead of eyeballing timings.
5. **Safe FBX export & round-trip check**:
   - Export mesh, armature, and clips with **Apply Transform OFF** (Blender documents Apply Transform as broken with armatures; transforms were already applied during cleanup), **Add Leaf Bones OFF**, and scale `1`.
   - Re-import into an empty Blender scene to confirm bone count, triangle count, height, and clip playback. When validating a new engine import pipeline (e.g., UE5 Skeletal Mesh import), verify scale with a known reference cube and confirm max 4 bone influences per vertex and loop flags.

## 6. Quick Failure Diagnostics

- **Floating prop parts** → Perspective reference sheet; switch to orthographic views and `parts.json` (§2).
- **Gear/weapon fused into hand** → Character sheet wasn't empty-handed; regenerate empty-handed and model props separately (§3).
- **Second face on back of head / extra limb** → View placed in wrong multiview slot or back view omitted (§3).
- **Clothes/gear stretch when arms lift** → Torso, vest, or coat has nonzero arm-bone weights (§4).
- **Spike pulling out of coat/gear** → Weights were smoothed across a tagged part boundary (§4).
- **Seam tears on head/hip turn** → Rigid part meets another bone's weight across an unsplit seam; inspect top-10 worst vertices in pose test (§4).
- **Twisted knees in animation** → Clip authored on a different rest pose (§5).
- **White discs / black triangles** → Zero-length or flipped normals from cleanup (§3).
- **Thin wires, antennas, straps, text missing** → Generators drop fine features; model them in code (§2).

---

Adapted from Kensei (`@0xKense1`), *"Create 3D Game Models for Free: Opus 5.5 + Blender + Tripo (15 Steps)"* (Nov 6, 2026) and Nov 11–12, 2026 clip hit-frame timing thread: https://x.com/0xKense1/status/2118717647357395170
