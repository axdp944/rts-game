"""Build the original Riverfront infantry art as modular, pivot-aligned GLB meshes."""

import json
from math import cos, pi, sin, sqrt
from pathlib import Path
import struct


OUTPUT = Path(__file__).resolve().parents[1] / "Intermediate/RiverfrontSources/Infantry"


def subtract(a, b):
    return tuple(x - y for x, y in zip(a, b))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def normalise(v):
    length = sqrt(dot(v, v))
    return tuple(x / length for x in v) if length > 1e-9 else (0.0, 0.0, 1.0)


def paint(hex_code, roughness):
    rgb = [int(hex_code[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(((x + 0.055) / 1.055) ** 2.4 if x > 0.04045 else x / 12.92 for x in rgb) + (roughness,)


FABRIC = [paint(c, 0.90) for c in ("4e5542", "68745b", "817455", "596451", "394435")]
VEST = paint("777659", 0.87)
HELMET = paint("787c60", 0.72)
STRAP = paint("4d5141", 0.87)
LEATHER = paint("46443e", 0.88)
SOLE = paint("282b29", 0.92)
FACE = paint("ad866b", 0.77)
JAW = paint("92715a", 0.83)
LENS = paint("292e30", 0.26)
FRAME = paint("3d4240", 0.71)
STEEL = paint("535858", 0.42)
POLYMER = paint("3d403e", 0.68)
EDGE = paint("82867d", 0.52)
OLIVE_BOX = paint("877e59", 0.86)
HANDGUARD = paint("52554b", 0.78)


def uniform(p):
    x, y, z = p
    pattern = sin(x * 83 + sin(z * 43)) + cos(y * 94 - z * 52) + 0.4 * sin(z * 109 + y * 44)
    return FABRIC[int((pattern + 2.4) * 1.04) % len(FABRIC)]


class Model:
    def __init__(self):
        self.positions = []
        self.normals = []
        self.colors = []
        self.indices = []

    def vertex(self, p, n, color):
        self.positions.append(p)
        self.normals.append(n)
        self.colors.append(color(p) if callable(color) else color)
        return len(self.positions) - 1

    def tri(self, a, b, c):
        pa, pb, pc = (self.positions[i] for i in (a, b, c))
        direction = cross(subtract(pb, pa), subtract(pc, pa))
        if dot(direction, direction) < 1e-15:
            return
        # The glTF export swaps Y and Z, which reverses the winding.
        if sum(dot(direction, self.normals[i]) for i in (a, b, c)) > 0:
            self.indices.extend((a, c, b))
        else:
            self.indices.extend((a, b, c))

    def grid(self, rows):
        for upper, lower in zip(rows, rows[1:]):
            for i in range(len(upper) - 1):
                self.tri(upper[i], upper[i + 1], lower[i + 1])
                self.tri(upper[i], lower[i + 1], lower[i])

    def box(self, center, size, bevel, color, pitch=0.0):
        half = tuple(v * 0.5 for v in size)
        bevel = min(bevel, min(half) * 0.88)
        core = tuple(v - bevel for v in half)
        angle = pitch * pi / 180.0
        def rotate(p):
            return (p[0] * cos(angle) + p[2] * sin(angle), p[1], -p[0] * sin(angle) + p[2] * cos(angle))

        for axis in range(3):
            first, second = [i for i in range(3) if i != axis]
            for sign in (-1, 1):
                rows = []
                for u in (-half[first], -core[first], core[first], half[first]):
                    row = []
                    for v in (-half[second], -core[second], core[second], half[second]):
                        point = [0.0, 0.0, 0.0]
                        point[axis], point[first], point[second] = sign * half[axis], u, v
                        inner = tuple(max(-s, min(s, p)) for s, p in zip(core, point))
                        n = normalise(subtract(point, inner))
                        fillet = rotate(tuple(p + bevel * v for p, v in zip(inner, n)))
                        row.append(self.vertex(tuple(p + o for p, o in zip(fillet, center)), rotate(n), color))
                    rows.append(row)
                self.grid(rows)

    def loft(self, profile, color, resolution=16):
        """Cross sections are given as height, fore offset, and two radii."""
        rows = []
        for index, (z, x, rx, ry) in enumerate(profile):
            before = profile[max(0, index - 1)]
            after = profile[min(len(profile) - 1, index + 1)]
            row = []
            for angle_index in range(resolution + 1):
                angle = angle_index * 2 * pi / resolution
                c, s = cos(angle), sin(angle)
                tangent = (-rx * s, ry * c, 0.0)
                slope = (after[1] - before[1] + (after[2] - before[2]) * c,
                         (after[3] - before[3]) * s, after[0] - before[0])
                n = normalise(cross(tangent, slope))
                row.append(self.vertex((x + rx * c, ry * s, z), n, color))
            rows.append(row)
        self.grid(rows)
        for profile_end, row, direction in ((profile[0], rows[0], -1), (profile[-1], rows[-1], 1)):
            center = self.vertex((profile_end[1], 0.0, profile_end[0]), (0, 0, direction), color)
            for first, second in zip(row, row[1:]):
                self.tri(center, first, second)

    def ellipsoid(self, center, size, color, rings=9, sides=16):
        rows = []
        for index in range(rings + 1):
            lat = pi * (index / rings - 0.5)
            row = []
            for side in range(sides + 1):
                lon = side * 2 * pi / sides
                offset = (cos(lat) * cos(lon), cos(lat) * sin(lon), sin(lat))
                point = tuple(c + o * s / 2 for c, o, s in zip(center, offset, size))
                n = normalise(tuple(v / s for v, s in zip(offset, size)))
                row.append(self.vertex(point, n, color))
            rows.append(row)
        self.grid(rows)

    def beam(self, start, end, width, color, sides=10):
        direction = normalise(subtract(end, start))
        up = (0, 0, 1) if abs(direction[2]) < 0.90 else (0, 1, 0)
        radial = normalise(cross(direction, up))
        across = cross(direction, radial)
        rows = []
        for point in (start, end):
            row = []
            for index in range(sides + 1):
                angle = index * 2 * pi / sides
                n = tuple(a * cos(angle) + b * sin(angle) for a, b in zip(radial, across))
                row.append(self.vertex(tuple(p + v * width * 0.5 for p, v in zip(point, n)), n, color))
            rows.append(row)
        self.grid(rows)
        for point, row, sign in zip((start, end), rows, (-1, 1)):
            center = self.vertex(point, tuple(n * sign for n in direction), color)
            for a, b in zip(row, row[1:]):
                self.tri(center, a, b)

    def export(self, name, output=OUTPUT, include_tangents=False):
        data = bytearray()
        views = []
        accessors = []

        def append(values, kind, component_type, packing, width, bounds=False):
            while len(data) % 4:
                data.append(0)
            offset = len(data)
            flat = values if width == 1 else [number for row in values for number in row]
            data.extend(struct.pack(f"<{len(flat)}{packing}", *flat))
            views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data) - offset})
            accessor = {"bufferView": len(views) - 1, "componentType": component_type,
                        "count": len(values), "type": kind}
            if bounds:
                accessor["min"] = [min(v) for v in zip(*values)]
                accessor["max"] = [max(v) for v in zip(*values)]
            accessors.append(accessor)
            return len(accessors) - 1

        positions = append([(x, z, y) for x, y, z in self.positions], "VEC3", 5126, "f", 3, True)
        normals = append([(x, z, y) for x, y, z in self.normals], "VEC3", 5126, "f", 3)
        colors = append(self.colors, "VEC4", 5126, "f", 4)
        attributes = {"POSITION": positions, "NORMAL": normals, "COLOR_0": colors}
        if include_tangents:
            # Object-space projected materials do not have a UV derivative to build a tangent from.
            tangents = []
            for n in self.normals:
                axis = (0, 0, 1) if abs(n[2]) < 0.90 else (0, 1, 0)
                x, y, z = normalise(cross(axis, n))
                tangents.append((x, z, y, -1.0))
            attributes["TANGENT"] = append(tangents, "VEC4", 5126, "f", 4)
        indices = append(self.indices, "SCALAR", 5123, "H", 1)
        gltf = {"asset": {"version": "2.0", "generator": "Riverfront mesh tools"},
                "scenes": [{"nodes": [0]}], "scene": 0,
                "nodes": [{"name": name, "mesh": 0}],
                "meshes": [{"name": name, "primitives": [{"attributes": attributes, "indices": indices}]}],
                "buffers": [{"byteLength": len(data)}], "bufferViews": views, "accessors": accessors}
        description = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        description += b" " * (-len(description) % 4)
        data += b"\0" * (-len(data) % 4)
        size = 28 + len(description) + len(data)
        path = output / f"{name}.glb"
        with path.open("wb") as out:
            out.write(struct.pack("<4sII", b"glTF", 2, size))
            out.write(struct.pack("<I4s", len(description), b"JSON") + description)
            out.write(struct.pack("<I4s", len(data), b"BIN\0") + data)
        print(f"{name}: {len(self.indices) // 3} triangles")


def torso():
    m = Model()
    m.loft([(-.05, -.02, .089, .137), (.08, -.018, .11, .134), (.16, -.012, .124, .15),
            (.25, 0, .143, .173), (.33, 0, .145, .193), (.41, -.008, .139, .204),
            (.47, -.013, .115, .176), (.515, -.011, .083, .106), (.54, -.011, .058, .061)], uniform)
    m.box((.092, 0, .291), (.174, .338, .331), .037, VEST, -5)
    m.box((-.075, 0, .29), (.144, .323, .293), .035, STRAP)
    m.box((.003, 0, .062), (.246, .308, .060), .016, STRAP)
    m.box((.127, 0, .062), (.026, .07, .043), .008, FRAME)
    for lateral in (-1.0, 1.0):
        y = .103 * lateral
        m.box((.024, y, .456), (.213, .060, .062), .019, VEST)
        m.box((.174, y, .209), (.078, .095, .145), .019, OLIVE_BOX, -5)
        m.box((.213, y, .248), (.017, .088, .054), .006, STRAP, -5)
        m.box((.123, .158 * lateral, .122), (.096, .062, .084), .014, STRAP)
    m.box((.176, 0, .239), (.070, .087, .117), .014, VEST)
    m.box((.190, -.064, .356), (.027, .105, .047), .006, STRAP)
    return m


def head():
    m = Model()
    m.loft([(-.145, -.022, .054, .052), (-.092, -.021, .063, .057),
            (-.066, .010, .082, .061), (-.042, .009, .098, .073),
            (.008, .005, .105, .087), (.058, -.004, .101, .089), (.104, -.008, .086, .079),
            (.142, -.014, .051, .049)], FACE, 20)
    m.ellipsoid((.101, 0, .014), (.056, .045, .065), FACE)
    m.ellipsoid((.077, 0, -.059), (.068, .101, .055), JAW)
    m.loft([(.06, -.025, .122, .108), (.072, -.012, .132, .122),
            (.112, -.019, .124, .119), (.158, -.028, .101, .101),
            (.194, -.029, .068, .071), (.215, -.031, .028, .033), (.22, -.031, .001, .001)], HELMET, 22)
    m.box((.095, 0, .045), (.065, .183, .050), .019, FRAME)
    for y in (-.044, .044):
        m.box((.126, y, .047), (.022, .073, .032), .008, LENS)
    for sign in (-1.0, 1.0):
        y = .096 * sign
        m.ellipsoid((-.023, y, .035), (.085, .046, .096), STRAP, 6, 10)
        m.beam((.007, y, .002), (.074, y * .59, -.062), .014, FRAME, 7)
    m.beam((-.007, -.112, .03), (.111, -.066, -.038), .012, FRAME, 7)
    return m


def pack():
    m = Model()
    m.box((-.012, 0, .006), (.272, .360, .423), .052, VEST)
    m.box((-.143, 0, .040), (.102, .309, .259), .034, OLIVE_BOX)
    m.box((-.151, 0, .144), (.086, .287, .085), .022, VEST)
    for y in (-.103, .103):
        m.box((-.193, y, .026), (.022, .032, .235), .009, STRAP)
        m.box((-.205, y, .064), (.022, .049, .036), .004, FRAME)
    m.box((-.076, 0, .216), (.099, .200, .031), .014, LEATHER)
    return m


def sleeve():
    m = Model()
    m.loft([(-.266, .008, .050, .046), (-.231, .010, .055, .051),
            (-.178, .015, .066, .059), (-.118, .009, .072, .068),
            (-.058, .005, .075, .071), (-.012, 0, .065, .069), (.038, -.004, .045, .052)], uniform, 16)
    m.box((.036, 0, -.081), (.074, .104, .101), .028, VEST)
    return m


def forearm():
    m = Model()
    m.loft([(-.217, -.001, .035, .036), (-.181, .004, .046, .039),
            (-.132, .006, .047, .045), (-.092, .01, .051, .047),
            (-.036, .005, .056, .050), (.014, 0, .052, .046)], uniform, 14)
    m.box((0.013, 0, -.238), (.065, .082, .105), .022, LEATHER, 8)
    m.ellipsoid((.037, -.030, -.245), (.054, .039, .058), LEATHER, 5, 8)
    return m


def pelvis():
    m = Model()
    m.loft([(-.121, -.033, .082, .110), (-.063, -.016, .117, .160),
            (-.017, -.012, .126, .171), (.056, -.012, .110, .156), (.091, -.015, .094, .144)], uniform)
    return m


def thigh():
    m = Model()
    m.loft([(-.451, .026, .063, .057), (-.400, .016, .069, .061),
            (-.339, .008, .078, .069), (-.293, .004, .087, .074),
            (-.236, -.005, .093, .078), (-.161, -.012, .103, .078),
            (-.085, -.026, .107, .085), (.018, -.025, .092, .079)], uniform)
    m.box((.007, .058, -.219), (.133, .086, .153), .021, uniform, 8)
    return m


def shin():
    m = Model()
    m.loft([(-.350, .004, .052, .053), (-.302, .008, .060, .058),
            (-.252, -.004, .062, .061), (-.188, -.012, .069, .064),
            (-.139, -.012, .071, .067), (-.089, -.008, .066, .065),
            (-.035, .004, .066, .062), (.033, .014, .066, .06)], uniform)
    m.box((.068, 0, -.041), (.056, .117, .137), .022, LEATHER, -8)
    m.box((.018, 0, -.368), (.159, .117, .144), .034, LEATHER)
    m.box((.074, 0, -.425), (.269, .143, .104), .041, LEATHER, -3)
    m.box((.080, 0, -.468), (.277, .147, .032), .012, SOLE)
    m.box((.149, 0, -.409), (.103, .134, .052), .022, FRAME)
    for z in (-.356, -.379, -.396):
        m.box((.087, 0, z), (.012, .083, .010), .004, STRAP)
    return m


def carbine():
    m = Model()
    m.box((-.047, 0, 0), (.271, .071, .096), .010, STEEL)
    m.box((-.058, 0, .054), (.256, .054, .023), .006, FRAME)
    m.beam((-.343, 0, .013), (-.147, 0, .013), .052, STEEL)
    m.box((-.31, 0, -.014), (.117, .059, .115), .013, POLYMER, -10)
    m.box((-.374, 0, -.012), (.018, .069, .123), .007, FRAME)
    m.box((.132, 0, -.004), (.153, .079, .077), .013, HANDGUARD)
    m.beam((.175, 0, .002), (.367, 0, .002), .031, STEEL)
    m.beam((.342, 0, .002), (.394, 0, .002), .041, EDGE)
    m.box((.033, 0, -.087), (.086, .055, .135), .010, POLYMER, -16)
    m.box((.054, 0, -.143), (.093, .052, .028), .008, FRAME)
    m.box((-.12, 0, -.092), (.054, .052, .103), .011, POLYMER, 19)
    m.box((-.043, 0, .091), (.071, .041, .054), .008, FRAME)
    m.beam((-.081, 0, .106), (.013, 0, .106), .045, LENS)
    return m


def saw():
    m = Model()
    m.box((-.035, 0, .004), (.352, .094, .135), .017, FRAME)
    m.box((-.018, 0, .075), (.259, .079, .036), .008, STEEL)
    m.box((.165, 0, -.021), (.198, .112, .097), .021, HANDGUARD)
    m.beam((.203, 0, .009), (.501, 0, .009), .043, STEEL)
    m.beam((.467, 0, .009), (.532, 0, .009), .054, EDGE)
    m.box((.002, .020, -.140), (.192, .153, .168), .032, OLIVE_BOX, -5)
    m.box((.006, .106, -.134), (.121, .019, .080), .008, VEST)
    m.box((-.392, 0, -.017), (.043, .075, .148), .013, POLYMER)
    m.beam((-.198, 0, .033), (-.395, 0, .033), .049, STEEL)
    m.beam((-.198, 0, -.046), (-.384, 0, -.076), .049, POLYMER)
    m.box((-.158, 0, -.095), (.058, .053, .104), .012, POLYMER, 18)
    m.beam((-.042, 0, .087), (-.015, 0, .152), .028, FRAME)
    m.beam((-.023, 0, .146), (.108, 0, .146), .037, POLYMER)
    for y in (-.062, .062):
        m.beam((.16, y, -.063), (.353, y, -.060), .022, STEEL)
    return m


def grenadier_rifle():
    m = Model()
    m.box((-.062, 0, .003), (.285, .077, .102), .013, STEEL)
    m.box((-.288, 0, -.017), (.231, .073, .116), .014, POLYMER, -8)
    m.box((-.402, 0, -.029), (.021, .076, .128), .005, FRAME)
    m.box((.161, 0, .003), (.245, .079, .085), .014, HANDGUARD)
    m.beam((.236, 0, .011), (.466, 0, .011), .031, STEEL)
    m.beam((.446, 0, .011), (.490, 0, .011), .042, EDGE)
    m.beam((-.146, 0, .042), (-.108, 0, .113), .025, FRAME)
    m.beam((.064, 0, .049), (.035, 0, .113), .025, FRAME)
    m.box((-.036, 0, .114), (.165, .035, .022), .005, POLYMER)
    m.box((.014, 0, -.094), (.075, .054, .112), .011, POLYMER, -15)
    m.box((-.132, 0, -.090), (.058, .052, .093), .012, POLYMER, 20)
    m.beam((.073, 0, -.088), (.336, 0, -.088), .098, FRAME, 14)
    m.beam((.294, 0, -.088), (.345, 0, -.088), .097, STEEL, 14)
    m.box((.178, 0, -.092), (.142, .111, .104), .021, HANDGUARD)
    return m


if __name__ == "__main__":
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, author in (("Torso", torso), ("Head", head), ("Pack", pack), ("Sleeve", sleeve),
                         ("Forearm", forearm), ("Pelvis", pelvis), ("Thigh", thigh), ("Shin", shin),
                         ("M4A1", carbine), ("M249", saw), ("M16A1_M203", grenadier_rifle)):
        author().export(f"SM_{name}")
