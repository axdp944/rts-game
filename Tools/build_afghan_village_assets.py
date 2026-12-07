"""Generate and import high-resolution sculpted Afghan Valley Village meshes & PBR materials.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/build_afghan_village_assets.py
"""

from __future__ import annotations

import math
import random
import struct
import zlib
from pathlib import Path

DEST_DIR = "/Game/Riverfront/AfghanVillage"


# =============================================================================
# Fast Pure-Python PNG & Noise Utilities
# =============================================================================

def _write_png_rgba(path: Path, width: int, height: int, rgba: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        s = y * stride
        raw.extend(rgba[s : s + stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 5)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def _hash2(ix: int, iy: int, seed: int) -> float:
    n = (ix * 374761393 + iy * 668265263 + seed * 1442695041) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFFFF) / 16777216.0


def _vnoise(x: float, y: float, period: int, seed: int) -> float:
    fx = math.floor(x)
    fy = math.floor(y)
    tx = x - fx
    ty = y - fy
    ux = tx * tx * (3.0 - 2.0 * tx)
    uy = ty * ty * (3.0 - 2.0 * ty)
    x0 = int(fx) % period
    y0 = int(fy) % period
    x1 = (x0 + 1) % period
    y1 = (y0 + 1) % period
    a = _hash2(x0, y0, seed)
    b = _hash2(x1, y0, seed)
    c = _hash2(x0, y1, seed)
    d = _hash2(x1, y1, seed)
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy


def _fbm(u: float, v: float, base_p: int, octaves: int, seed: int) -> float:
    val = 0.0
    amp = 0.5
    tot = 0.0
    p = base_p
    for i in range(octaves):
        val += amp * _vnoise(u * p, v * p, p, seed + i * 31)
        tot += amp
        amp *= 0.5
        p *= 2
    return val / tot


def _height_to_normal_png(path: Path, hmap: list[float], size: int, strength: float = 3.2) -> None:
    buf = bytearray(size * size * 4)
    idx = 0
    for y in range(size):
        ym = (y - 1) % size
        yp = (y + 1) % size
        for x in range(size):
            xm = (x - 1) % size
            xp = (x + 1) % size
            dx = (hmap[y * size + xp] - hmap[y * size + xm]) * strength
            dy = (hmap[yp * size + x] - hmap[ym * size + x]) * strength
            nz = 1.0
            inv = 1.0 / math.sqrt(dx * dx + dy * dy + nz * nz)
            buf[idx] = max(0, min(255, int((-dx * inv * 0.5 + 0.5) * 255.0)))
            buf[idx + 1] = max(0, min(255, int((-dy * inv * 0.5 + 0.5) * 255.0)))
            buf[idx + 2] = max(0, min(255, int((nz * inv * 0.5 + 0.5) * 255.0)))
            buf[idx + 3] = 255
            idx += 4
    _write_png_rgba(path, size, size, bytes(buf))


# =============================================================================
# Procedural 512x512 PBR Texture Generators
# =============================================================================

def generate_mud_plaster_textures(out_dir: Path, size: int = 256) -> tuple[Path, Path]:
    """Weathered hand-packed Afghan kacha mud-brick plaster with rain streaks & straw flecks."""
    albedo = bytearray(size * size * 4)
    hmap = [0.0] * (size * size)
    inv = 1.0 / size
    idx = 0
    for y in range(size):
        v = y * inv
        for x in range(size):
            u = x * inv
            coarse = _fbm(u, v, 6, 4, 101)
            fine = _fbm(u, v, 24, 3, 202)
            # Subtle mud-brick courses showing through worn plaster
            row = int(v * 12.0)
            bu = (u * 6.0 + (0.5 if row % 2 else 0.0)) % 1.0
            bv = (v * 12.0) % 1.0
            mortar = 1.0 if (bu < 0.05 or bv < 0.07) else 0.0
            # Vertical rain weathering streaks from parapet top
            streak = _fbm(u * 3.0, v * 0.5, 8, 3, 303)
            rain = max(0.0, (streak - 0.45) * 1.4) * (1.0 - v * 0.65)
            # Straw chaff flecks
            fleck = 1.0 if _hash2(x, y, 404) > 0.988 else 0.0

            h = coarse * 0.55 + fine * 0.35 - mortar * 0.14 - rain * 0.08
            hmap[y * size + x] = h

            base_r = 198.0 + (coarse - 0.5) * 34.0 + (fine - 0.5) * 18.0 - mortar * 16.0 - rain * 24.0 + fleck * 24.0
            base_g = 170.0 + (coarse - 0.5) * 28.0 + (fine - 0.5) * 15.0 - mortar * 14.0 - rain * 20.0 + fleck * 20.0
            base_b = 126.0 + (coarse - 0.5) * 22.0 + (fine - 0.5) * 12.0 - mortar * 12.0 - rain * 16.0 + fleck * 12.0
            albedo[idx] = max(0, min(255, int(base_r)))
            albedo[idx + 1] = max(0, min(255, int(base_g)))
            albedo[idx + 2] = max(0, min(255, int(base_b)))
            albedo[idx + 3] = 255
            idx += 4
    d_path = out_dir / "T_AfghanMudPlaster_D.png"
    n_path = out_dir / "T_AfghanMudPlaster_N.png"
    _write_png_rgba(d_path, size, size, bytes(albedo))
    _height_to_normal_png(n_path, hmap, size, strength=4.2)
    return d_path, n_path


def generate_river_stone_textures(out_dir: Path, size: int = 256) -> tuple[Path, Path]:
    """Dry-stacked Afghan river cobbles & stone masonry with dusty ochre mortar crevices."""
    albedo = bytearray(size * size * 4)
    hmap = [0.0] * (size * size)
    inv = 1.0 / size
    # Voronoi cobble centers in tileable [0, 1)^2
    rng = random.Random(777)
    cells = 9
    pts = []
    for cy in range(cells):
        for cx in range(cells):
            pts.append((cx + 0.18 + rng.random() * 0.64, cy + 0.18 + rng.random() * 0.64, rng.random()))

    idx = 0
    for y in range(size):
        v = y * inv
        gy = v * cells
        cy0 = int(math.floor(gy))
        for x in range(size):
            u = x * inv
            gx = u * cells
            cx0 = int(math.floor(gx))
            d1, d2, tone = 9.0, 9.0, 0.5
            for oy in (-1, 0, 1):
                for ox in (-1, 0, 1):
                    nx = (cx0 + ox) % cells
                    ny = (cy0 + oy) % cells
                    px, py, pt = pts[ny * cells + nx]
                    dx = (px + (cx0 + ox - nx)) - gx
                    dy = (py + (cy0 + oy - ny)) - gy
                    dist = math.sqrt(dx * dx + dy * dy * 1.45)  # slightly flattened horizontal stones
                    if dist < d1:
                        d2 = d1
                        d1 = dist
                        tone = pt
                    elif dist < d2:
                        d2 = dist
            edge = max(0.0, min(1.0, (d2 - d1) * 4.5))
            grain = _fbm(u, v, 16, 3, 505)
            h = edge * 0.72 + grain * 0.28
            hmap[y * size + x] = h

            rock_lum = 128.0 + tone * 62.0 + (grain - 0.5) * 30.0
            r = rock_lum * 1.07 * edge + 112.0 * (1.0 - edge)
            g = rock_lum * 0.99 * edge + 96.0 * (1.0 - edge)
            b = rock_lum * 0.87 * edge + 72.0 * (1.0 - edge)
            albedo[idx] = max(0, min(255, int(r)))
            albedo[idx + 1] = max(0, min(255, int(g)))
            albedo[idx + 2] = max(0, min(255, int(b)))
            albedo[idx + 3] = 255
            idx += 4
    d_path = out_dir / "T_AfghanRiverStone_D.png"
    n_path = out_dir / "T_AfghanRiverStone_N.png"
    _write_png_rgba(d_path, size, size, bytes(albedo))
    _height_to_normal_png(n_path, hmap, size, strength=5.0)
    return d_path, n_path


def generate_timber_textures(out_dir: Path, size: int = 256) -> tuple[Path, Path]:
    """Weathered Afghan cedar timber planks & poles."""
    albedo = bytearray(size * size * 4)
    hmap = [0.0] * (size * size)
    inv = 1.0 / size
    idx = 0
    for y in range(size):
        v = y * inv
        for x in range(size):
            u = x * inv
            grain = _fbm(u * 4.0, v * 0.7, 8, 4, 606)
            plank = 1.0 if ((u * 5.0) % 1.0) < 0.045 else 0.0
            h = grain * 0.7 - plank * 0.35
            hmap[y * size + x] = h
            r = (116.0 + grain * 48.0) * (1.0 - plank * 0.40)
            g = (86.0 + grain * 36.0) * (1.0 - plank * 0.40)
            b = (56.0 + grain * 24.0) * (1.0 - plank * 0.40)
            albedo[idx] = max(0, min(255, int(r)))
            albedo[idx + 1] = max(0, min(255, int(g)))
            albedo[idx + 2] = max(0, min(255, int(b)))
            albedo[idx + 3] = 255
            idx += 4
    d_path = out_dir / "T_AfghanTimber_D.png"
    n_path = out_dir / "T_AfghanTimber_N.png"
    _write_png_rgba(d_path, size, size, bytes(albedo))
    _height_to_normal_png(n_path, hmap, size, strength=3.6)
    return d_path, n_path


def generate_grass_blades_texture(out_dir: Path, size: int = 256) -> Path:
    """Alpha-masked golden-tan & dry-olive Afghan scrub grass tuft."""
    buf = bytearray(size * size * 4)
    rng = random.Random(909)
    # Draw 48 curving tapered grass blades & dry stems from bottom (y=size-1) upward
    blades = []
    for _ in range(48):
        bx = rng.uniform(0.10, 0.90)
        bh = rng.uniform(0.42, 0.95)
        lean = rng.uniform(-0.30, 0.30)
        w0 = rng.uniform(0.011, 0.022)
        greenish = rng.random() > 0.45
        blades.append((bx, bh, lean, w0, greenish))

    for y in range(size):
        t = 1.0 - (y / float(size - 1))  # 0 at bottom, 1 at top
        for x in range(size):
            u = x / float(size - 1)
            hit_a = 0.0
            hit_g = False
            for bx, bh, lean, w0, greenish in blades:
                if t > bh:
                    continue
                nt = t / bh
                cx = bx + lean * (nt * nt)
                hw = w0 * (1.0 - nt * 0.88)
                if abs(u - cx) <= hw:
                    hit_a = 1.0
                    hit_g = greenish
                    break
            idx = (y * size + x) * 4
            if hit_a > 0.5:
                shade = 0.70 + 0.30 * t
                if hit_g:
                    buf[idx] = int(128 * shade)
                    buf[idx + 1] = int(138 * shade)
                    buf[idx + 2] = int(68 * shade)
                else:
                    buf[idx] = int(184 * shade)
                    buf[idx + 1] = int(156 * shade)
                    buf[idx + 2] = int(92 * shade)
                buf[idx + 3] = 255
            else:
                buf[idx] = 148
                buf[idx + 1] = 136
                buf[idx + 2] = 82
                buf[idx + 3] = 0
    path = out_dir / "T_DryGrassBlades_RGBA.png"
    _write_png_rgba(path, size, size, bytes(buf))
    return path


def generate_poplar_leaves_texture(out_dir: Path, size: int = 256) -> Path:
    """Alpha-masked airy Afghan valley poplar twigs & fine sunlit leaves."""
    buf = bytearray(size * size * 4)
    rng = random.Random(1212)
    leaves = []
    for _ in range(220):
        ang = rng.uniform(0.0, math.tau)
        rad = math.sqrt(rng.random()) * 0.43
        lx = 0.5 + math.cos(ang) * rad * 0.86
        ly = 0.5 + math.sin(ang) * rad * 0.96
        lr = rng.uniform(0.016, 0.032)
        gold = rng.random() > 0.55
        leaves.append((lx, ly, lr, gold))

    for y in range(size):
        v = y / float(size - 1)
        for x in range(size):
            u = x / float(size - 1)
            hit = False
            gold_hit = False
            twig = False
            # Thin central branch & two side twigs
            if abs(u - 0.5) < 0.008 and v > 0.14 and v < 0.96:
                twig = True
            elif abs((u - 0.5) - (0.65 - v) * 0.55) < 0.006 and 0.25 < v < 0.65:
                twig = True
            elif abs((u - 0.5) + (0.75 - v) * 0.50) < 0.006 and 0.30 < v < 0.75:
                twig = True
            for lx, ly, lr, gold in leaves:
                dx = (u - lx) * 1.25
                dy = (v - ly)
                if dx * dx + dy * dy <= lr * lr:
                    hit = True
                    gold_hit = gold
                    break
            idx = (y * size + x) * 4
            if hit:
                shade = 0.74 + 0.26 * (1.0 - v)
                if gold_hit:
                    buf[idx] = int(178 * shade)
                    buf[idx + 1] = int(156 * shade)
                    buf[idx + 2] = int(88 * shade)
                else:
                    buf[idx] = int(106 * shade)
                    buf[idx + 1] = int(124 * shade)
                    buf[idx + 2] = int(66 * shade)
                buf[idx + 3] = 255
            elif twig:
                buf[idx] = 108
                buf[idx + 1] = 88
                buf[idx + 2] = 64
                buf[idx + 3] = 255
            else:
                buf[idx] = 128
                buf[idx + 1] = 130
                buf[idx + 2] = 74
                buf[idx + 3] = 0
    path = out_dir / "T_PoplarLeaves_RGBA.png"
    _write_png_rgba(path, size, size, bytes(buf))
    return path


# =============================================================================
# Sculpted OBJ Mesh Builders (cm, Z-up)
# =============================================================================

class ObjBuilder:
    def __init__(self) -> None:
        self.verts: list[tuple[float, float, float]] = []
        self.uvs: list[tuple[float, float]] = []
        self.groups: dict[str, list[tuple[tuple[int, int], tuple[int, int], tuple[int, int]]]] = {}

    def add_quad(self, mat: str, p0, p1, p2, p3, uv0, uv1, uv2, uv3) -> None:
        i0 = len(self.verts) + 1
        self.verts.extend([p0, p1, p2, p3])
        t0 = len(self.uvs) + 1
        self.uvs.extend([uv0, uv1, uv2, uv3])
        g = self.groups.setdefault(mat, [])
        g.append(((i0, t0), (i0 + 1, t0 + 1), (i0 + 2, t0 + 2)))
        g.append(((i0, t0), (i0 + 2, t0 + 2), (i0 + 3, t0 + 3)))

    def add_box(self, mat: str, cx: float, cy: float, cz: float, sx: float, sy: float, sz: float, uv_scale: float = 0.005) -> None:
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        x0, x1 = cx - hx, cx + hx
        y0, y1 = cy - hy, cy + hy
        z0, z1 = cz - hz, cz + hz
        # +X, -X, +Y, -Y, +Z, -Z
        self.add_quad(mat, (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1),
                      (0, 0), (sy * uv_scale, 0), (sy * uv_scale, sz * uv_scale), (0, sz * uv_scale))
        self.add_quad(mat, (x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1),
                      (0, 0), (sy * uv_scale, 0), (sy * uv_scale, sz * uv_scale), (0, sz * uv_scale))
        self.add_quad(mat, (x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1),
                      (0, 0), (sx * uv_scale, 0), (sx * uv_scale, sz * uv_scale), (0, sz * uv_scale))
        self.add_quad(mat, (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1),
                      (0, 0), (sx * uv_scale, 0), (sx * uv_scale, sz * uv_scale), (0, sz * uv_scale))
        self.add_quad(mat, (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
                      (0, 0), (sx * uv_scale, 0), (sx * uv_scale, sy * uv_scale), (0, sy * uv_scale))
        self.add_quad(mat, (x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0),
                      (0, 0), (sx * uv_scale, 0), (sx * uv_scale, sy * uv_scale), (0, sy * uv_scale))

    def add_sculpted_box(self, mat: str, cx: float, cy: float, cz: float, sx: float, sy: float, sz: float,
                         sub_x: int, sub_y: int, sub_z: int, wobble: float, crest_wobble: float, seed: int) -> None:
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        def disp(px: float, py: float, pz: float) -> tuple[float, float, float]:
            n1 = _vnoise(px * 0.012 + 3.1, pz * 0.014 + py * 0.012, 32, seed) - 0.5
            n2 = _vnoise(py * 0.015 - 1.7, pz * 0.018 + px * 0.01, 32, seed + 17) - 0.5
            top_t = max(0.0, (pz - (cz + hz - 35.0)) / 35.0)
            return (px + n1 * wobble, py + n2 * wobble, pz + (n1 + n2) * crest_wobble * top_t)

        # Build 4 vertical subdivided faces + top cap
        for face in range(4):
            cols = sub_x if face in (2, 3) else sub_y
            rows = sub_z
            for r in range(rows):
                for c in range(cols):
                    u0, u1 = c / cols, (c + 1) / cols
                    v0, v1 = r / rows, (r + 1) / rows
                    def pt(u: float, v: float):
                        z = cz - hz + v * sz
                        if face == 0:   return disp(cx + hx, cy - hy + u * sy, z)
                        elif face == 1: return disp(cx - hx, cy + hy - u * sy, z)
                        elif face == 2: return disp(cx + hx - u * sx, cy + hy, z)
                        else:           return disp(cx - hx + u * sx, cy - hy, z)
                    len_h = sy if face in (0, 1) else sx
                    self.add_quad(mat, pt(u0, v0), pt(u1, v0), pt(u1, v1), pt(u0, v1),
                                  (u0 * len_h * 0.004, v0 * sz * 0.004), (u1 * len_h * 0.004, v0 * sz * 0.004),
                                  (u1 * len_h * 0.004, v1 * sz * 0.004), (u0 * len_h * 0.004, v1 * sz * 0.004))
        # Top face
        self.add_quad(mat,
                      disp(cx - hx, cy - hy, cz + hz), disp(cx + hx, cy - hy, cz + hz),
                      disp(cx + hx, cy + hy, cz + hz), disp(cx - hx, cy + hy, cz + hz),
                      (0, 0), (sx * 0.004, 0), (sx * 0.004, sy * 0.004), (0, sy * 0.004))

    def add_cylinder(self, mat: str, x0: float, y0: float, z0: float, x1: float, y1: float, z1: float,
                     r0: float, r1: float, segs: int = 10) -> None:
        dx, dy, dz = x1 - x0, y1 - y0, z1 - z0
        L = math.sqrt(dx * dx + dy * dy + dz * dz)
        if L < 1e-4:
            return
        ax, ay, az = dx / L, dy / L, dz / L
        # Perpendicular basis
        if abs(az) < 0.9:
            ux, uy, uz = -ay, ax, 0.0
        else:
            ux, uy, uz = 1.0, 0.0, 0.0
        ul = math.sqrt(ux * ux + uy * uy + uz * uz)
        ux, uy, uz = ux / ul, uy / ul, uz / ul
        vx, vy, vz = ay * uz - az * uy, az * ux - ax * uz, ax * uy - ay * ux
        for i in range(segs):
            a0 = (i / segs) * math.tau
            a1 = ((i + 1) / segs) * math.tau
            c0, s0 = math.cos(a0), math.sin(a0)
            c1, s1 = math.cos(a1), math.sin(a1)
            p00 = (x0 + (ux * c0 + vx * s0) * r0, y0 + (uy * c0 + vy * s0) * r0, z0 + (uz * c0 + vz * s0) * r0)
            p10 = (x0 + (ux * c1 + vx * s1) * r0, y0 + (uy * c1 + vy * s1) * r0, z0 + (uz * c1 + vz * s1) * r0)
            p11 = (x1 + (ux * c1 + vx * s1) * r1, y1 + (uy * c1 + vy * s1) * r1, z1 + (uz * c1 + vz * s1) * r1)
            p01 = (x1 + (ux * c0 + vx * s0) * r1, y1 + (uy * c0 + vy * s0) * r1, z1 + (uz * c0 + vz * s0) * r1)
            self.add_quad(mat, p00, p10, p11, p01, (i / segs, 0), ((i + 1) / segs, 0), ((i + 1) / segs, L * 0.005), (i / segs, L * 0.005))

    def write(self, path: Path) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        lines = ["# Procedural Afghan Village Mesh\n"]
        for v in self.verts:
            lines.append(f"v {v[0]:.2f} {v[1]:.2f} {v[2]:.2f}\n")
        for vt in self.uvs:
            lines.append(f"vt {vt[0]:.4f} {vt[1]:.4f}\n")
        for mat, tris in self.groups.items():
            lines.append(f"usemtl {mat}\n")
            for a, b, c in tris:
                lines.append(f"f {a[0]}/{a[1]} {b[0]}/{b[1]} {c[0]}/{c[1]}\n")
        path.write_text("".join(lines), encoding="utf-8")


def build_afghan_house_obj(path: Path) -> None:
    b = ObjBuilder()
    # Dry-stacked river-stone terrace foundation (extends 85cm underground for slope seating)
    b.add_sculpted_box("M_AfghanRiverStone", 0, 0, -15, 836, 636, 140, 8, 6, 3, wobble=9.0, crest_wobble=4.0, seed=11)
    # Sculpted uneven kacha mud-brick main house body
    b.add_sculpted_box("M_AfghanMudPlaster", 0, 0, 200, 790, 590, 290, 10, 8, 6, wobble=12.0, crest_wobble=10.0, seed=22)
    # Weathered rooftop parapet walls
    b.add_sculpted_box("M_AfghanMudPlaster", 0, -278, 368, 790, 36, 52, 8, 1, 2, wobble=6.0, crest_wobble=11.0, seed=31)
    b.add_sculpted_box("M_AfghanMudPlaster", 0,  278, 368, 790, 36, 52, 8, 1, 2, wobble=6.0, crest_wobble=11.0, seed=32)
    b.add_sculpted_box("M_AfghanMudPlaster", -378, 0, 368, 36, 540, 52, 1, 6, 2, wobble=6.0, crest_wobble=11.0, seed=33)
    b.add_sculpted_box("M_AfghanMudPlaster",  378, 0, 368, 36, 540, 52, 1, 6, 2, wobble=6.0, crest_wobble=11.0, seed=34)
    # Uneven protruding cedar roof vigas (poles)
    rng = random.Random(42)
    for i in range(6):
        vx = -310 + i * 124 + rng.uniform(-12, 12)
        vy0 = -335 - rng.uniform(0, 22)
        vy1 = 335 + rng.uniform(0, 22)
        vz = 315 + rng.uniform(-6, 6)
        b.add_cylinder("M_AfghanTimber", vx, vy0, vz, vx, vy1, vz + rng.uniform(-4, 4), 7.5, 6.8, segs=8)
    # Recessed wooden plank door + lintel on -Y front
    b.add_box("M_AfghanTimber", -95, -296, 148, 108, 18, 196)
    b.add_box("M_AfghanTimber", -95, -304, 252, 134, 24, 18)
    # Recessed shuttered windows on -Y and +Y faces
    for wx in (165, -250):
        b.add_box("M_AfghanTimber", wx, -296, 195, 86, 16, 98)
        b.add_box("M_AfghanTimber", wx, -304, 248, 108, 22, 14)
    for wx in (-180, 180):
        b.add_box("M_AfghanTimber", wx, 296, 195, 86, 16, 98)
        b.add_box("M_AfghanTimber", wx, 304, 248, 108, 22, 14)
    # Leaning wooden roof ladder on +X wall
    b.add_cylinder("M_AfghanTimber", 442, -95, 40, 405, -95, 395, 4.5, 4.0, segs=6)
    b.add_cylinder("M_AfghanTimber", 442, -45, 40, 405, -45, 395, 4.5, 4.0, segs=6)
    for r in range(7):
        t = (r + 1) / 8.0
        b.add_cylinder("M_AfghanTimber", 442 - 37 * t, -95, 40 + 355 * t, 442 - 37 * t, -45, 40 + 355 * t, 3.0, 3.0, segs=6)
    b.write(path)


def build_afghan_wall_obj(path: Path) -> None:
    b = ObjBuilder()
    # Dry-stone footing course
    b.add_sculpted_box("M_AfghanRiverStone", 0, 0, 15, 610, 76, 90, 8, 2, 2, wobble=7.0, crest_wobble=4.0, seed=51)
    # Rough hand-packed kacha mud wall with weathered irregular crest
    b.add_sculpted_box("M_AfghanMudPlaster", 0, 0, 148, 600, 58, 186, 10, 2, 4, wobble=10.0, crest_wobble=13.0, seed=52)
    b.write(path)


def build_concrete_culvert_obj(path: Path) -> None:
    b = ObjBuilder()
    # Weathered concrete drain pipe running along Y (spanning 1020cm under dirt road into both ditches)
    b.add_cylinder("M_AfghanRiverStone", 0, -510, 48, 0, 510, 48, 46.0, 46.0, segs=16)
    # Dark recessed bore openings at both pipe mouths
    b.add_cylinder("M_AfghanTimber", 0, -514, 48, 0, -504, 48, 36.0, 36.0, segs=14)
    b.add_cylinder("M_AfghanTimber", 0, 504, 48, 0, 514, 48, 36.0, 36.0, segs=14)
    # Dry-stone headwalls stabilizing both ditch banks
    b.add_sculpted_box("M_AfghanRiverStone", 0, -475, 58, 210, 48, 132, 4, 1, 3, wobble=6.0, crest_wobble=6.0, seed=61)
    b.add_sculpted_box("M_AfghanRiverStone", 0,  475, 58, 210, 48, 132, 4, 1, 3, wobble=6.0, crest_wobble=6.0, seed=62)
    b.write(path)


def build_boulder_obj(path: Path) -> None:
    b = ObjBuilder()
    # Displaced UV sphere boulder seated firmly into ground
    rings, segs = 7, 10
    pts = []
    for r in range(rings + 1):
        phi = (r / rings) * math.pi
        row = []
        for s in range(segs):
            theta = (s / segs) * math.tau
            nx = math.sin(phi) * math.cos(theta)
            ny = math.sin(phi) * math.sin(theta)
            nz = math.cos(phi)
            n = _vnoise(nx * 2.2 + 4.0, ny * 2.2 + nz * 1.8 + 4.0, 16, 88)
            rad = 58.0 * (0.76 + 0.44 * n)
            px = nx * rad * 1.25
            py = ny * rad * 1.05
            pz = nz * rad * 0.72 + 28.0
            row.append((px, py, pz))
        pts.append(row)
    for r in range(rings):
        for s in range(segs):
            sn = (s + 1) % segs
            b.add_quad("M_AfghanRiverStone", pts[r][s], pts[r + 1][s], pts[r + 1][sn], pts[r][sn],
                       (s / segs, r / rings), (s / segs, (r + 1) / rings), ((s + 1) / segs, (r + 1) / rings), ((s + 1) / segs, r / rings))
    b.write(path)


def build_dry_grass_obj(path: Path) -> None:
    b = ObjBuilder()
    rng = random.Random(1337)
    for i in range(6):
        ang = (i / 6.0) * math.pi + rng.uniform(-0.18, 0.18)
        cx = rng.uniform(-22, 22)
        cy = rng.uniform(-22, 22)
        w = rng.uniform(42, 58)
        h = rng.uniform(54, 78)
        dx, dy = math.cos(ang) * w, math.sin(ang) * w
        b.add_quad("M_DryGrassClump", (cx - dx, cy - dy, -4), (cx + dx, cy + dy, -4),
                   (cx + dx, cy + dy, h), (cx - dx, cy - dy, h), (0, 1), (1, 1), (1, 0), (0, 0))
    b.write(path)


def build_poplar_tree_obj(path: Path) -> None:
    b = ObjBuilder()
    # Slender pale-barked Afghan poplar trunk + 3 upper branches
    b.add_cylinder("M_AfghanTimber", 0, 0, -20, 4, 2, 420, 16.0, 10.5, segs=8)
    b.add_cylinder("M_AfghanTimber", 4, 2, 420, -10, 8, 860, 10.5, 4.0, segs=7)
    b.add_cylinder("M_AfghanTimber", 2, 1, 360, 68, 42, 660, 6.5, 2.5, segs=6)
    b.add_cylinder("M_AfghanTimber", -2, 4, 460, -64, -36, 740, 5.8, 2.2, segs=6)
    # Airy vertical poplar crown foliage cards
    rng = random.Random(2026)
    for i in range(14):
        z = 320 + (i / 13.0) * 560
        rad_t = 1.0 - abs((z - 580.0) / 340.0)
        span = 75.0 + 75.0 * max(0.25, rad_t)
        ang = i * 1.15 + rng.uniform(-0.2, 0.2)
        ox = math.cos(ang) * rng.uniform(0, 38)
        oy = math.sin(ang) * rng.uniform(0, 38)
        dx, dy = math.cos(ang) * span, math.sin(ang) * span
        b.add_quad("M_PoplarLeaves", (ox - dx, oy - dy, z - span * 0.65), (ox + dx, oy + dy, z - span * 0.65),
                   (ox + dx, oy + dy, z + span * 0.65), (ox - dx, oy - dy, z + span * 0.65), (0, 1), (1, 1), (1, 0), (0, 0))
    b.write(path)


# =============================================================================
# Unreal Engine 5.8 Import & Material Creation
# =============================================================================

def main() -> None:
    import unreal

    root = Path(unreal.Paths.project_dir()).resolve()
    staging = root / "Intermediate/RiverfrontSources/AfghanVillage"
    staging.mkdir(parents=True, exist_ok=True)

    # 1. Generate textures & sculpted OBJ meshes
    mud_d, mud_n = generate_mud_plaster_textures(staging)
    stone_d, stone_n = generate_river_stone_textures(staging)
    timb_d, timb_n = generate_timber_textures(staging)
    grass_t = generate_grass_blades_texture(staging)
    poplar_t = generate_poplar_leaves_texture(staging)

    obj_specs = [
        ("SM_AfghanHouse", build_afghan_house_obj),
        ("SM_AfghanWallSegment", build_afghan_wall_obj),
        ("SM_ConcreteCulvert", build_concrete_culvert_obj),
        ("SM_AfghanBoulder", build_boulder_obj),
        ("SM_DryGrassClump", build_dry_grass_obj),
        ("SM_PoplarTree", build_poplar_tree_obj),
    ]
    for name, builder in obj_specs:
        builder(staging / f"{name}.obj")

    editor = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    graph = unreal.MaterialEditingLibrary
    if not editor.does_directory_exist(DEST_DIR):
        editor.make_directory(DEST_DIR)

    def import_tex(png_path: Path, is_normal: bool = False):
        task = unreal.AssetImportTask()
        task.filename = str(png_path)
        task.destination_path = DEST_DIR
        task.destination_name = png_path.stem
        task.automated = True
        task.replace_existing = True
        task.save = True
        tools.import_asset_tasks([task])
        tex = editor.load_asset(f"{DEST_DIR}/{png_path.stem}")
        if is_normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        tex.set_editor_property("never_stream", True)
        editor.save_loaded_asset(tex, False)
        return tex

    def make_pbr_mat(name: str, diff_tex, norm_tex=None, rough: float = 0.88, masked: bool = False):
        path = f"{DEST_DIR}/{name}"
        if editor.does_asset_exist(path):
            editor.delete_asset(path)
        mat = tools.create_asset(name, DEST_DIR, unreal.Material, unreal.MaterialFactoryNew())
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        if masked:
            mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
            mat.set_editor_property("two_sided", True)
            mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
            mat.set_editor_property("opacity_mask_clip_value", 0.35)
        tex_node = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -380, -120)
        tex_node.texture = diff_tex
        ok_bc = graph.connect_material_property(tex_node, "", unreal.MaterialProperty.MP_BASE_COLOR)
        ok_mask = True
        if masked:
            ok_mask = graph.connect_material_property(tex_node, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
            # Soft two-sided backlit foliage glow so shadow sides never turn black
            sub_mul = graph.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, -240)
            sub_mul.set_editor_property("const_b", 0.55)
            graph.connect_material_expressions(tex_node, "", sub_mul, "A")
            graph.connect_material_property(sub_mul, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
        ok_n = True
        if norm_tex is not None:
            n_node = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -380, 140)
            n_node.texture = norm_tex
            n_node.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
            ok_n = graph.connect_material_property(n_node, "", unreal.MaterialProperty.MP_NORMAL)
        r_node = graph.create_material_expression(mat, unreal.MaterialExpressionConstant, -220, 40)
        r_node.set_editor_property("r", rough)
        graph.connect_material_property(r_node, "", unreal.MaterialProperty.MP_ROUGHNESS)
        graph.recompile_material(mat)
        editor.save_loaded_asset(mat, False)
        unreal.log(f"AFGHAN_MAT_BUILT {name} bc={ok_bc} mask={ok_mask} norm={ok_n}")
        return mat

    mats = {
        "M_AfghanMudPlaster": make_pbr_mat("M_AfghanMudPlaster", import_tex(mud_d), import_tex(mud_n, True), 0.92, False),
        "M_AfghanRiverStone": make_pbr_mat("M_AfghanRiverStone", import_tex(stone_d), import_tex(stone_n, True), 0.88, False),
        "M_AfghanTimber": make_pbr_mat("M_AfghanTimber", import_tex(timb_d), import_tex(timb_n, True), 0.84, False),
        "M_DryGrassClump": make_pbr_mat("M_DryGrassClump", import_tex(grass_t), None, 0.85, True),
        "M_PoplarLeaves": make_pbr_mat("M_PoplarLeaves", import_tex(poplar_t), None, 0.78, True),
    }

    for name, _ in obj_specs:
        obj_path = staging / f"{name}.obj"
        pipeline = unreal.InterchangeGenericAssetsPipeline()
        pipeline.common_meshes_properties.recompute_normals = True
        pipeline.mesh_pipeline.create_physics_asset = False
        pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
        stack = unreal.InterchangePipelineStackOverride()
        stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

        task = unreal.AssetImportTask()
        task.filename = str(obj_path)
        task.destination_path = DEST_DIR
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.options = stack
        tools.import_asset_tasks([task])

        mesh = editor.load_asset(f"{DEST_DIR}/{name}")
        if not mesh:
            raise RuntimeError(f"Failed to import {name}")
        static_mats = mesh.get_editor_property("static_materials")
        for idx, slot in enumerate(static_mats):
            sname = str(slot.get_editor_property("material_slot_name"))
            for mkey, mat_obj in mats.items():
                if mkey.lower() in sname.lower():
                    mesh.set_material(idx, mat_obj)
                    break
        editor.save_loaded_asset(mesh, False)
        unreal.log(f"AFGHAN_ASSET_IMPORTED {mesh.get_path_name()} slots={len(static_mats)}")


if __name__ == "__main__":
    main()
