"""Headless Blender runner and BMesh QA helpers for ModernCombatRTS 3D asset pipelines."""

from __future__ import annotations

import subprocess
from collections.abc import Sequence
from pathlib import Path


def run_blender_script(
    blender_exe: str | Path,
    script_path: str | Path,
    extra_args: Sequence[str] = (),
    *,
    timeout_sec: float | None = 300.0,
) -> subprocess.CompletedProcess[str]:
    """Run a Blender Python script headlessly with --python-exit-code 1 and fail loudly on error."""
    exe = Path(blender_exe)
    script = Path(script_path)
    if not exe.is_file():
        raise FileNotFoundError(f"Blender executable not found: {exe}")
    if not script.is_file():
        raise FileNotFoundError(f"Blender script not found: {script}")

    cmd = [str(exe), "--background", "--python-exit-code", "1", "--python", str(script)]
    if extra_args:
        cmd.append("--")
        cmd.extend(extra_args)

    proc = subprocess.run(cmd, text=True, capture_output=True, timeout=timeout_sec, check=False)
    if proc.returncode != 0:
        raise RuntimeError(
            f"Blender script failed (exit={proc.returncode}): {script}\n"
            f"--- stderr ---\n{proc.stderr.strip()}\n--- stdout (tail) ---\n{proc.stdout[-2000:].strip()}"
        )
    return proc


def audit_bmesh_stats(bm, name: str, *, max_tris: int = 25000) -> dict[str, int | float | bool | str]:
    """Audit vertex/triangle counts, open boundary edges, and non-manifold edges on a Blender BMesh."""
    bm.verts.ensure_lookup_table()
    bm.edges.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    tri_count = sum(max(0, len(face.verts) - 2) for face in bm.faces)
    boundary_edges = sum(1 for edge in bm.edges if edge.is_boundary)
    non_manifold_edges = sum(1 for edge in bm.edges if not edge.is_manifold and not edge.is_boundary)
    zero_area_faces = sum(1 for face in bm.faces if face.calc_area() <= 1e-8)

    within_budget = tri_count <= max_tris
    status = "OK" if within_budget and non_manifold_edges == 0 else "WARN"
    print(
        f"BLENDER_QA {status} mesh={name} verts={len(bm.verts)} tris={tri_count} "
        f"max_tris={max_tris} boundary_edges={boundary_edges} "
        f"non_manifold={non_manifold_edges} zero_area_faces={zero_area_faces}"
    )
    return {
        "name": name,
        "verts": len(bm.verts),
        "tris": tri_count,
        "max_tris": max_tris,
        "boundary_edges": boundary_edges,
        "non_manifold_edges": non_manifold_edges,
        "zero_area_faces": zero_area_faces,
        "within_budget": within_budget,
    }
