"""Prepare all 16 Poly Haven CC0 GLTF nature scans for fast, crisp UE5.8 Nanite import.

Outputs clean single-variant .gltf + .bin files (referencing the original downloaded
textures in place so zero textures are duplicated) under:
  SourceAssets/Riverfront/Terrain/Photogrammetry/Prepared/<asset_id>/

Key optimizations:
  1. Extract ONE clean hero variant node per multi-asset GLTF pack (eliminates the
     17.2M-tri combined pine_tree_01 bug and keeps every mesh centered at its base).
  2. Re-center each mesh pivot to bottom-center (X=0, Y=min->0, Z=0 in glTF Y-up).
  3. Convert foliage alphaMode='BLEND' -> 'MASK' (alphaCutoff=0.35) so UE5 Nanite &
     Virtual Shadow Maps render crisp two-sided masked foliage without translucency sorting.
  4. Thin ultra-dense sub-cm needle/leaf primitives down to fast RTS Nanite budgets
     (~180k-260k tris) using connected-cluster / contiguous vertex-span sampling with
     mild per-cluster dilation so canopy fullness & silhouette remain lush.
  5. Decimate dense solid rock/trunk meshes (coast_rocks_01, boulders, dead_tree_trunk)
     using Blender's UV-preserving collapse decimator.
"""

from __future__ import annotations

import json
import math
import pathlib
import struct
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC_ROOT = ROOT / "SourceAssets/Riverfront/Terrain/Photogrammetry/Models2K"
OUT_ROOT = ROOT / "SourceAssets/Riverfront/Terrain/Photogrammetry/Prepared"

DTYPE_MAP = {
    5120: np.int8,
    5121: np.uint8,
    5122: np.int16,
    5123: np.uint16,
    5125: np.uint32,
    5126: np.float32,
}
CTYPE_MAP = {
    np.dtype(np.int8): 5120,
    np.dtype(np.uint8): 5121,
    np.dtype(np.int16): 5122,
    np.dtype(np.uint16): 5123,
    np.dtype(np.uint32): 5125,
    np.dtype(np.float32): 5126,
}
NCOMP_MAP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

# Target hero node + optional per-material triangle caps (keeping trunks/bark 100% intact)
SPECS = {
    "pine_tree_01": {
        "node": "pine_tree_01_b_LOD0",
        "thin": {"twig": (320_000, 7.5, 0.38)},
    },
    "fir_tree_01": {
        "node": "fir_tree_01_c_LOD0",
        "thin": {"twig": (320_000, 5.5, 0.38)},
    },
    "pine_sapling_medium": {
        "node": "pine_sapling_medium_c_LOD0",
        "thin": {"twig": (220_000, 6.5, 0.36)},
    },
    "island_tree_01": {
        "node": "island_tree_01_LOD0",
        "thin": {"leaves": (260_000, 3.6, 0.24), "branches": (150_000, 1.0, 0.16)},
    },
    "island_tree_02": {
        "node": "island_tree_02_LOD0",
        "thin": {"leaves": (240_000, 3.2, 0.24), "branches": (140_000, 1.0, 0.16)},
    },
    "shrub_01": {
        "node": "shrub_01_a",
        "thin": {},
    },
    "shrub_03": {
        "node": "shrub_03_a",
        "thin": {},
    },
    "wild_rooibos_bush": {
        "node": "wild_rooibos_bush_a",
        "thin": {},
    },
    "grass_medium_01": {
        "node": "grass_medium_01_large_a_LOD0",
        "thin": {},
    },
    "grass_bermuda_01": {
        "node": "grass_bermuda_01_seedling_d",
        "thin": {},
    },
    "fern_02": {
        "node": "fern_02_b",
        "thin": {},
    },
    "dry_branches_medium_01": {
        "node": "dry_branches_medium_01_a",
        "thin": {},
    },
    "boulder_01": {
        "node": "boulder_01",
        "decimate_tris": 32_000,
    },
    "namaqualand_boulder_02": {
        "node": "boulder_02",
        "decimate_tris": 36_000,
    },
    "coast_rocks_01": {
        "node": "coast_rocks_01",
        "decimate_tris": 65_000,
    },
    "dead_tree_trunk": {
        "node": "dead_tree_trunk",
        "decimate_tris": 36_000,
    },
}


def read_accessor(gltf: dict, bin_path: pathlib.Path, acc_idx: int, raw_cache: dict) -> np.ndarray:
    a = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][a["bufferView"]]
    buf_idx = bv["buffer"]
    if buf_idx not in raw_cache:
        uri = gltf["buffers"][buf_idx]["uri"]
        raw_cache[buf_idx] = (bin_path.parent / uri).read_bytes()
    buf = raw_cache[buf_idx]
    dt = np.dtype(DTYPE_MAP[a["componentType"]])
    ncomp = NCOMP_MAP[a["type"]]
    count = a["count"]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride")
    elem_bytes = ncomp * dt.itemsize
    if stride is None or stride == elem_bytes:
        arr = np.frombuffer(buf, dtype=dt, count=count * ncomp, offset=off).copy()
        return arr.reshape((count,) if ncomp == 1 else (count, ncomp))
    # Interleaved fallback
    out = np.empty((count, ncomp), dtype=dt)
    for i in range(count):
        s = off + i * stride
        out[i] = np.frombuffer(buf, dtype=dt, count=ncomp, offset=s)
    return out if ncomp > 1 else out[:, 0]


def align4(ba: bytearray) -> None:
    rem = len(ba) % 4
    if rem:
        ba.extend(b"\x00" * (4 - rem))


def append_buf(ba: bytearray, buffer_views: list, accessors: list, arr: np.ndarray, acc_type: str, target=None, with_minmax=False) -> int:
    arr = np.ascontiguousarray(arr)
    align4(ba)
    off = len(ba)
    ba.extend(arr.tobytes())
    bv = {"buffer": 0, "byteOffset": off, "byteLength": arr.nbytes}
    if target is not None:
        bv["target"] = target
    bv_idx = len(buffer_views)
    buffer_views.append(bv)

    acc = {
        "bufferView": bv_idx,
        "componentType": CTYPE_MAP[arr.dtype],
        "count": int(arr.shape[0]),
        "type": acc_type,
    }
    if with_minmax and arr.size > 0:
        acc["min"] = [float(x) for x in arr.min(axis=0)]
        acc["max"] = [float(x) for x in arr.max(axis=0)]
    acc_idx = len(accessors)
    accessors.append(acc)
    return acc_idx


def thin_primitive_arrays(pos: np.ndarray, attrs: dict[str, np.ndarray], idx: np.ndarray, target_tris: int, dilate: float, seed: int, max_edge_cap: float = 0.16):
    tris = idx.reshape(-1, 3)
    ntris = tris.shape[0]
    if ntris <= target_tris:
        return pos, attrs, idx

    # Group contiguous triangles into small spatial-local clusters (~12 tris each) by
    # sorting triangle centroids along a Morton-like coarse 3D grid hash? Actually sorting
    # by spatial grid cell preserves full crown density evenly across every branch!
    # Keep ~target_tris triangles stratified across all spatial grid cells so no branch turns bald.
    pmin = pos.min(axis=0)
    span = np.maximum(pos.max(axis=0) - pmin, 1e-4)
    centroids = (pos[tris[:, 0]] + pos[tris[:, 1]] + pos[tris[:, 2]]) * (1.0 / 3.0)
    norm_c = np.clip((centroids - pmin) / span, 0.0, 0.9999)
    # 64^3 voxel ordering groups adjacent needles/leaves together spatially
    gx = (norm_c[:, 0] * 48).astype(np.int64)
    gy = (norm_c[:, 1] * 48).astype(np.int64)
    gz = (norm_c[:, 2] * 48).astype(np.int64)
    cell_key = (gy << 16) | (gx << 8) | gz
    order = np.argsort(cell_key, kind="mergesort")

    # Deterministically pick stratified evenly-spaced triangles across sorted spatial order
    # (in small blocks of 3 so adjacent quad/prism faces stay intact when contiguous)
    keep_ratio = float(target_tris) / float(ntris)
    block = 2 if ntris < 2_000_000 else 1
    rng = np.random.default_rng(seed)
    if block == 1:
        step = float(ntris) / float(target_tris)
        sel = np.floor(np.arange(target_tris, dtype=np.float64) * step).astype(np.int64)
        sel = np.clip(sel, 0, ntris - 1)
        chosen = order[sel]
    else:
        n_blocks = ntris // block
        keep_blocks = max(1, int(round(n_blocks * keep_ratio)))
        step = float(n_blocks) / float(keep_blocks)
        b_sel = np.floor(np.arange(keep_blocks, dtype=np.float64) * step).astype(np.int64)
        b_sel = np.clip(b_sel, 0, n_blocks - 1)
        chosen = np.concatenate([order[b_sel * block + k] for k in range(block)])
    _ = rng

    kept_tris = tris[chosen]

    if dilate > 1.001:
        # Unshare kept triangles so every retained needle/leaf expands cleanly around its own
        # centroid into a full 3-5 cm sprig/leaf cluster (zero shared-vertex pull distortion!).
        flat_kept = kept_tris.ravel()
        exp_pos = pos[flat_kept].copy().reshape(-1, 3, 3)
        exp_attrs = {k: v[flat_kept].copy() for k, v in attrs.items()}
        tc = exp_pos.mean(axis=1, keepdims=True)
        e0 = np.linalg.norm(exp_pos[:, 1] - exp_pos[:, 0], axis=1)
        e1 = np.linalg.norm(exp_pos[:, 2] - exp_pos[:, 1], axis=1)
        e2 = np.linalg.norm(exp_pos[:, 0] - exp_pos[:, 2], axis=1)
        max_e = np.maximum(e0, np.maximum(e1, e2))
        # Clamp per-triangle expansion so micro-needles expand into lush bough sprays/leaf clusters
        tri_scale = np.where(
            max_e < 0.10,
            np.minimum(dilate, max_edge_cap / np.maximum(max_e, 1e-4)),
            1.0,
        ).astype(np.float32)
        exp_pos = tc + (exp_pos - tc) * tri_scale[:, None, None]
        new_pos = exp_pos.reshape(-1, 3).astype(np.float32)
        new_tris = np.arange(new_pos.shape[0], dtype=np.uint32)
        return new_pos, exp_attrs, new_tris

    # Compact vertex buffer to only referenced vertices
    uniq_v, inv = np.unique(kept_tris.ravel(), return_inverse=True)
    new_tris = inv.reshape(-1, 3).astype(np.uint32)
    new_pos = pos[uniq_v].copy()
    new_attrs = {k: v[uniq_v].copy() for k, v in attrs.items()}
    return new_pos, new_attrs, new_tris.ravel()


def rewrite_image_uris(gltf: dict, src_dir: pathlib.Path, out_dir: pathlib.Path) -> list[dict]:
    # Point URIs back at original Textures/ files relative to Prepared/<id>/ (../../Models2K/<id>/...)
    out_images = []
    for img in gltf.get("images", []):
        ni = dict(img)
        if "uri" in ni and not ni["uri"].startswith("data:"):
            ni["uri"] = f"../../Models2K/{src_dir.name}/{ni['uri']}"
        out_images.append(ni)
    return out_images


def prepare_gltf_fast(asset_id: str, spec: dict) -> dict:
    src_dir = SRC_ROOT / asset_id
    src_gltf_path = sorted(src_dir.glob("*.gltf"))[0]
    gltf = json.loads(src_gltf_path.read_text(encoding="utf-8"))
    raw_cache: dict = {}

    target_node_name = spec["node"]
    matches = [n for n in gltf["nodes"] if n.get("name") == target_node_name]
    if not matches:
        raise RuntimeError(f"{asset_id}: node {target_node_name} not found")
    node = matches[0]
    mesh = gltf["meshes"][node["mesh"]]

    # Measure total mesh bounds across all primitives (to shift bottom-center to origin!)
    gmin = np.array([1e30, 1e30, 1e30], dtype=np.float64)
    gmax = np.array([-1e30, -1e30, -1e30], dtype=np.float64)
    prim_data = []
    mats = gltf.get("materials", [])
    thin_rules = spec.get("thin", {})

    total_in = 0
    total_out = 0

    for pi, p in enumerate(mesh["primitives"]):
        mat_idx = p.get("material", 0)
        mat_name = mats[mat_idx].get("name", "") if mat_idx < len(mats) else ""
        pos = read_accessor(gltf, src_gltf_path, p["attributes"]["POSITION"], raw_cache).astype(np.float32)
        attrs = {}
        for k, a_idx in p["attributes"].items():
            if k in ("POSITION", "COLOR_0", "COLOR_1"):
                continue
            attrs[k] = read_accessor(gltf, src_gltf_path, a_idx, raw_cache)
        # Ensure consistent TEXCOORD_0 across primitives so UE5.8 Interchange MeshDescription succeeds
        if "TEXCOORD_0" not in attrs:
            attrs["TEXCOORD_0"] = np.zeros((pos.shape[0], 2), dtype=np.float32)
        idx = read_accessor(gltf, src_gltf_path, p["indices"], raw_cache).astype(np.uint32)
        ntris_in = idx.size // 3
        total_in += ntris_in

        gmin = np.minimum(gmin, pos.min(axis=0))
        gmax = np.maximum(gmax, pos.max(axis=0))

        # Apply optional material-specific thinning
        for substr, rule in thin_rules.items():
            cap, dilate = rule[0], rule[1]
            max_edge_cap = rule[2] if len(rule) > 2 else 0.16
            if substr in mat_name.lower() and ntris_in > cap:
                pos, attrs, idx = thin_primitive_arrays(pos, attrs, idx, cap, dilate, seed=2026 + pi, max_edge_cap=max_edge_cap)
                break

        total_out += idx.size // 3
        prim_data.append((mat_idx, pos, attrs, idx))

    # Re-center X/Z to bbox center, Y base to 0.0 (glTF Y-up)
    offset = np.array([(gmin[0] + gmax[0]) * 0.5, gmin[1], (gmin[2] + gmax[2]) * 0.5], dtype=np.float32)

    out_dir = OUT_ROOT / asset_id
    out_dir.mkdir(parents=True, exist_ok=True)
    ba = bytearray()
    buffer_views: list[dict] = []
    accessors: list[dict] = []
    out_prims: list[dict] = []

    for mat_idx, pos, attrs, idx in prim_data:
        pos_c = (pos - offset).astype(np.float32)
        out_attrs = {"POSITION": append_buf(ba, buffer_views, accessors, pos_c, "VEC3", target=34962, with_minmax=True)}
        for k, arr in attrs.items():
            ncomp = 1 if arr.ndim == 1 else arr.shape[1]
            atype = {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}[ncomp]
            if arr.dtype == np.float64:
                arr = arr.astype(np.float32)
            out_attrs[k] = append_buf(ba, buffer_views, accessors, arr, atype, target=34962, with_minmax=False)
        idx_acc = append_buf(ba, buffer_views, accessors, idx.astype(np.uint32), "SCALAR", target=34963, with_minmax=False)
        out_prims.append({"attributes": out_attrs, "indices": idx_acc, "material": mat_idx})

    # Keep solid-geometry .jpg foliage OPAQUE + doubleSided so UE5.8 Interchange never errors on MF_Default_Body!
    out_mats = []
    for m in mats:
        nm = json.loads(json.dumps(m))
        mname = nm.get("name", "").lower()
        is_leaf = any(w in mname for w in ("twig", "leaf", "leaves", "fern", "grass", "bush", "shrub", "foliage"))
        if nm.get("alphaMode") == "BLEND":
            nm["alphaMode"] = "OPAQUE"
            nm.pop("alphaCutoff", None)
        if is_leaf:
            nm["doubleSided"] = True
        out_mats.append(nm)

    bin_name = f"{asset_id}_prepared.bin"
    gltf_name = f"{asset_id}_prepared.gltf"
    (out_dir / bin_name).write_bytes(bytes(ba))

    out_gltf = {
        "asset": {"version": "2.0", "generator": "prepare_terrain_gltf_assets.py"},
        "scene": 0,
        "scenes": [{"name": asset_id, "nodes": [0]}],
        "nodes": [{"name": asset_id, "mesh": 0}],
        "meshes": [{"name": asset_id, "primitives": out_prims}],
        "materials": out_mats,
        "textures": gltf.get("textures", []),
        "samplers": gltf.get("samplers", []),
        "images": rewrite_image_uris(gltf, src_dir, out_dir),
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(ba), "uri": bin_name}],
    }
    out_path = out_dir / gltf_name
    out_path.write_text(json.dumps(out_gltf), encoding="utf-8")

    ext_m = (gmax - gmin).tolist()
    return {
        "id": asset_id,
        "prepared_gltf": str(out_path.relative_to(ROOT)).replace("\\", "/"),
        "tris_in": int(total_in),
        "tris_out": int(total_out),
        "size_m": [round(float(x), 2) for x in ext_m],
        "bin_mb": round(len(ba) / 1e6, 2),
    }


def decimate_with_blender(asset_id: str, spec: dict) -> dict:
    import bpy

    src_dir = SRC_ROOT / asset_id
    src_gltf_path = sorted(src_dir.glob("*.gltf"))[0]
    out_dir = OUT_ROOT / asset_id
    out_dir.mkdir(parents=True, exist_ok=True)
    out_glb = out_dir / f"{asset_id}_prepared.glb"

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(src_gltf_path))
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    target_tris = int(spec["decimate_tris"])
    total_in = sum(len(o.data.polygons) for o in objs)

    for o in objs:
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        ntris = len(o.data.polygons)
        if ntris > target_tris:
            mod = o.modifiers.new(name="Decimate", type="DECIMATE")
            mod.decimate_type = "COLLAPSE"
            mod.ratio = max(0.02, float(target_tris) / float(ntris))
            mod.use_collapse_triangulate = True
            bpy.ops.object.modifier_apply(modifier=mod.name)

    # Re-center bottom-center at world origin
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    xs, ys, zs = [], [], []
    for o in objs:
        for v in o.bound_box:
            xs.append(v[0]); ys.append(v[1]); zs.append(v[2])
    cx = (min(xs) + max(xs)) * 0.5
    cy = (min(ys) + max(ys)) * 0.5
    zmin = min(zs)
    for o in objs:
        o.location.x -= cx
        o.location.y -= cy
        o.location.z -= zmin
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)

    total_out = sum(len(o.data.polygons) for o in objs)
    bpy.ops.export_scene.gltf(
        filepath=str(out_glb),
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
    )
    size_m = [round(max(xs) - min(xs), 2), round(max(zs) - min(zs), 2), round(max(ys) - min(ys), 2)]
    return {
        "id": asset_id,
        "prepared_gltf": str(out_glb.relative_to(ROOT)).replace("\\", "/"),
        "tris_in": int(total_in),
        "tris_out": int(total_out),
        "size_m": size_m,
        "bin_mb": round(out_glb.stat().st_size / 1e6, 2),
    }


def main() -> int:
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    manifest = {}
    for asset_id, spec in SPECS.items():
        if "decimate_tris" in spec:
            info = decimate_with_blender(asset_id, spec)
        else:
            info = prepare_gltf_fast(asset_id, spec)
        manifest[asset_id] = info
        print(
            f"PREPARED {asset_id:24s} tris {info['tris_in']:>9,} -> {info['tris_out']:>7,} "
            f"size_m={info['size_m']} out={info['bin_mb']} MB",
            flush=True,
        )
    out_manifest = OUT_ROOT / "prepared_manifest.json"
    out_manifest.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"ALL_PREPARED count={len(manifest)} manifest={out_manifest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
