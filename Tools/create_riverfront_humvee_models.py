"""Build Riverfront's Humvee art as pivot-aligned static meshes with animation pivots."""

from math import cos, pi, sin
from pathlib import Path


from create_riverfront_squad_models import Model, cross, dot, normalise, paint, subtract

OUTPUT = Path(__file__).resolve().parents[1] / "Intermediate/RiverfrontSources/Humvee"
SAND = paint("c4b38f", 0.79)
TOP = paint("cdbd99", 0.76)
EDGE = paint("a39473", 0.84)
DIRT = paint("817253", 0.94)
SEAM = paint("554d3e", 0.90)
GLASS = paint("3e5960", 0.14)
GLASS_EDGE = paint("353d3b", 0.35)
RUBBER = paint("484641", 0.92)
TREAD = paint("58554e", 0.88)
STEEL = paint("444640", 0.68)
DARK = paint("282b29", 0.71)
HARDWARE = paint("746e5f", 0.58)
LENS = paint("d8d3b6", 0.24)
AMBER = paint("b67739", 0.50)
RED = paint("794035", 0.49)
OLIVE = paint("666e42", 0.82)
RIB = paint("85865b", 0.75)


def body_paint(point):
    x, y, z = point
    dust = max(0.0, min(1.0, (1.20 - z) / 0.64))
    variation = 0.95 + 0.047 * sin(x * 11.0 + z * 4.0) * cos(y * 13.0 - z * 7.0)
    return tuple(variation * (a + (b - a) * dust * 0.67) for a, b in zip(SAND[:3], DIRT[:3])) + (SAND[3],)


def face(mesh, points, normal, colour):
    indices = [mesh.vertex(point, normal, colour) for point in points]
    for index in range(1, len(indices) - 1):
        mesh.tri(indices[0], indices[index], indices[index + 1])


def panel(mesh, points, shift, colour, edge=EDGE):
    """Give a convex plate visible edge thickness."""
    outward = normalise(cross(subtract(points[1], points[0]), subtract(points[2], points[0])))
    if dot(outward, shift) > 0:
        outward = tuple(-value for value in outward)
    back = [tuple(a + b for a, b in zip(point, shift)) for point in points]
    face(mesh, points, outward, colour)
    face(mesh, back, tuple(-value for value in outward), edge)
    for index, point in enumerate(points):
        next_index = (index + 1) % len(points)
        side = normalise(cross(subtract(points[next_index], point), outward))
        if dot(side, subtract(points[(index + 2) % len(points)], point)) > 0:
            side = tuple(-value for value in side)
        face(mesh, [point, points[next_index], back[next_index], back[index]], side, edge)


def ring(m, outside, inside, normal, color):
    """Connect matching outlines, keeping the aperture open."""
    for i in range(len(outside)):
        j = (i + 1) % len(outside)
        face(m, [outside[i], outside[j], inside[j], inside[i]], normal, color)


def rounded(cx, cy, width, height, radius, steps=5):
    points = []
    for corner, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for i in range(steps + 1):
            a = (corner + i / steps) * pi / 2
            points.append(
                (
                    cx + sx * (width / 2 - radius) + radius * cos(a),
                    cy + sy * (height / 2 - radius) + radius * sin(a),
                )
            )
    return points


def line(m, points, size, color, sides=10):
    for a, b in zip(points, points[1:]):
        m.beam(a, b, size, color, sides)


def nose(m):
    # Crown the hood and roll the shoulders down into the outer wings.
    stations = [
        (0.77, 1.525, 0.84, 1.39),
        (0.96, 1.525, 0.82, 1.385),
        (1.42, 1.467, 0.785, 1.355),
        (1.92, 1.387, 0.755, 1.293),
        (2.24, 1.326, 0.71, 1.267),
        (2.305, 1.302, 0.69, 1.245),
    ]
    for side in (-1, 1):
        rows = []
        for x, z, shoulder, wing in stations:
            rows.append(
                [
                    (x, side * y, h)
                    for y, h in [
                        (0, z),
                        (shoulder - 0.045, z - 0.016),
                        (shoulder, z - 0.036),
                        (0.96, wing + 0.025),
                        (1.12, wing),
                        (1.146, wing - 0.031),
                    ]
                ]
            )
        for a, b in zip(rows, rows[1:]):
            for i in range(len(a) - 1):
                quad = [a[i], b[i], b[i + 1], a[i + 1]]
                n = normalise(cross(subtract(b[i], a[i]), subtract(a[i + 1], a[i])))
                if n[2] < 0:
                    n = tuple(-v for v in n)
                face(m, quad, n, body_paint)
        line(m, [r[2] for r in rows], 0.010, SEAM, 8)
        # Metal apron runs continuously from the hood shoulder to the wheel opening.
        edge = [
            (0.77, 1.39),
            (0.91, 1.38),
            (1.14, 1.37),
            (1.45, 1.35),
            (1.71, 1.32),
            (1.98, 1.28),
            (2.17, 1.26),
            (2.305, 1.245),
        ]
        arch = [
            (0.77, 0.78),
            (0.91, 0.81),
            (1.14, 1.061),
            (1.45, 1.138),
            (1.71, 1.112),
            (1.98, 0.967),
            (2.17, 0.947),
            (2.305, 0.956),
        ]
        for i in range(len(edge) - 1):
            pts = [(x, side * 1.144, z - 0.025) for x, z in (edge[i], edge[i + 1], arch[i + 1], arch[i])]
            panel(m, pts, (0, -side * 0.19, 0), body_paint)
        # The pressed lip rises out of the fender over the tire.
        for (x, z), (xx, zz) in zip(arch, arch[1:]):
            panel(
                m,
                [
                    (x, side * 1.145, z + 0.046),
                    (xx, side * 1.145, zz + 0.046),
                    (xx, side * 1.164, zz - 0.023),
                    (x, side * 1.164, z - 0.023),
                ],
                (0, -side * 0.035, -0.010),
                body_paint,
            )
        m.box((0.864, side * 1.153, 1.238), (0.043, 0.032, 0.125), 0.009, HARDWARE, -12)
        m.box((0.86, side * 1.17, 1.239), (0.059, 0.017, 0.052), 0.006, DARK, -12)

    # Inset black plenum under inclined, overlapping stamped vent blades.
    def hood_z(x):
        return 1.497 - (x - 1.18) * 0.148

    corners = [
        (x, y, hood_z(x) + 0.013)
        for x, y in ((1.19, -0.385), (1.974, -0.385), (1.974, 0.385), (1.19, 0.385))
    ]
    panel(m, corners, (0, 0, -0.018), DARK)
    line(m, corners + corners[:1], 0.019, EDGE)
    for i in range(11):
        x = 1.222 + 0.066 * i
        z = hood_z(x) + 0.019
        panel(
            m,
            [
                (x, -0.357, z + 0.011),
                (x, 0.357, z + 0.011),
                (x + 0.042, 0.355, z - 0.006),
                (x + 0.042, -0.355, z - 0.006),
            ],
            (0, 0, -0.008),
            TOP,
            DIRT,
        )

    # Seven punched grille apertures with rolled lips and a shared radiator behind them.
    m.box((2.238, 0, 1.107), (0.079, 1.55, 0.352), 0.025, DARK)
    for i in range(-35, 36):
        m.beam((2.285, i * 0.016, 0.951), (2.285, i * 0.016, 1.255), 0.0051, STEEL, 5)
    for i in range(22):
        z = 0.955 + i * 0.014
        m.beam((2.288, -0.53, z), (2.288, 0.53, z), 0.0046, HARDWARE, 5)
    for i in range(-3, 4):
        y = i * 0.134

        def loop(w, h, r, x):
            return [(x, u, v) for u, v in rounded(y, 1.107, w, h, r)]

        ring(m, loop(0.134, 0.373, 0.004, 2.31), loop(0.091, 0.292, 0.043, 2.31), (1, 0, 0), SAND)
        ring(m, loop(0.091, 0.292, 0.043, 2.31), loop(0.082, 0.279, 0.037, 2.293), (1, 0, 0), DIRT)
    for s in (-1, 1):
        y = s * 0.632

        def surround(w, h, r, x):
            return [(x, u, v) for u, v in rounded(y, 1.111, w, h, r, 8)]

        ring(m, surround(0.328, 0.369, 0.014, 2.31), surround(0.232, 0.232, 0.115, 2.31), (1, 0, 0), SAND)
        rings = [
            (2.289, 0.117, DIRT),
            (2.317, 0.113, HARDWARE),
            (2.327, 0.101, STEEL),
            (2.314, 0.092, DARK),
            (2.302, 0.078, paint("bbc2bb", 0.24)),
            (2.284, 0.026, LENS),
        ]
        for (x, r, c), (xx, rr, cc) in zip(rings, rings[1:]):
            a = [(x, y + r * cos(i * pi / 24), 1.111 + r * sin(i * pi / 24)) for i in range(48)]
            b = [(xx, y + rr * cos(i * pi / 24), 1.111 + rr * sin(i * pi / 24)) for i in range(48)]
            ring(m, a, b, (1, 0, 0), cc)
        m.ellipsoid((2.311, y, 1.108), (0.020, 0.049, 0.053), LENS)
        for k in range(-4, 5):
            dy = k * 0.017
            h = (0.088**2 - dy**2) ** 0.5
            m.beam((2.316, y + dy, 1.111 - h), (2.316, y + dy, 1.111 + h), 0.0042, LENS, 6)
        # Broad squared lamp pods on both wings, with a separate amber lens.
        panel(
            m,
            [
                (2.305, s * 0.797, 0.950),
                (2.305, s * 1.14, 0.944),
                (2.305, s * 1.14, 1.217),
                (2.305, s * 1.109, 1.251),
                (2.305, s * 0.797, 1.279),
            ],
            (-0.14, 0, 0),
            body_paint,
        )
        for x, w, col in ((2.313, 0.144, DIRT), (2.324, 0.127, HARDWARE), (2.334, 0.109, AMBER)):
            m.beam((x - 0.014, s * 0.989, 1.102), (x, s * 0.989, 1.102), w, col, 24)
        m.box((2.337, s * 0.989, 1.076), (0.022, 0.119, 0.029), 0.008, TOP)
        m.box((2.298, s * 1.09, 0.924), (0.12, 0.165, 0.038), 0.009, EDGE)
        for yb in (0.468, 0.783):
            for z in (0.956, 1.269):
                m.beam((2.309, s * yb, z), (2.323, s * yb, z), 0.021, HARDWARE, 6)
        # Narrow asymmetric tow brackets and exposed suspension below the nose.
        line(
            m,
            [
                (2.322, s * 0.485, 0.908),
                (2.36, s * 0.485, 0.861),
                (2.365, s * 0.485, 0.814),
                (2.353, s * 0.556, 0.810),
                (2.328, s * 0.561, 0.902),
            ],
            0.025,
            STEEL,
        )
        m.box((1.53, s * 0.47, 0.69), (1.32, 0.156, 0.193), 0.027, DARK)
        m.beam((1.47, s * 0.34, 0.511), (1.47, s * 0.926, 0.508), 0.081, STEEL, 12)
        for x in (1.38, 1.58):
            line(
                m,
                [(x + 0.13, s * 0.34, 0.640), (x, s * 0.93, 0.424), (x - 0.13, s * 0.34, 0.641)],
                0.061,
                STEEL,
            )
        coil = [
            (1.54 + 0.073 * cos(i * pi / 8), s * 0.79 + 0.073 * sin(i * pi / 8), 0.534 + i * 0.0031)
            for i in range(81)
        ]
        line(m, coil, 0.023, STEEL, 6)
        line(
            m,
            [
                (1.12, s * 0.545, 1.500),
                (1.09, s * 0.54, 1.554),
                (1.035, s * 0.54, 1.561),
                (1.015, s * 0.544, 1.509),
            ],
            0.025,
            HARDWARE,
        )
    panel(
        m,
        [(2.31, -0.566, 0.90), (2.31, 0.566, 0.90), (2.28, 0.467, 0.617), (2.28, -0.467, 0.617)],
        (-0.085, 0, 0),
        DARK,
    )
    for s in (-1, 1):
        m.box((2.314, s * 0.239, 0.781), (0.012, 0.150, 0.052), 0.005, STEEL)


def windshield_point(y, z):
    return (0.845 - (z - 1.52) * 0.258, y, z)


def cab(m, glazing=False):
    # All window rings and panes use the same opening outline.
    for side in (-1, 1):

        def front(w, h, r):
            return [windshield_point(y, z) for y, z in rounded(side * 0.464, 1.815, w, h, r)]

        aperture = front(0.815, 0.436, 0.025)
        if glazing:
            face(m, [(x - 0.018, y, z) for x, y, z in aperture], (1, 0, 0.258), GLASS)
        else:
            ring(m, front(0.922, 0.613, 0.012), front(0.841, 0.459, 0.031), (1, 0, 0.258), body_paint)
            ring(m, front(0.841, 0.459, 0.031), aperture, (1, 0, 0.258), RUBBER)
            top = windshield_point(side * 0.56, 2.048)
            tip = windshield_point(side * 0.256, 1.747)
            m.beam((top[0] + 0.033, top[1], top[2]), (tip[0] + 0.033, tip[1], tip[2]), 0.013, STEEL, 8)
            line(
                m,
                [(0.806, side * 0.20, 1.711), (0.805, side * 0.30, 1.765), (0.776, side * 0.47, 1.865)],
                0.021,
                DARK,
            )
        for xc in (0.123, -0.855):

            def door(w, h, r, d):
                return [(x, side * d, z) for x, z in rounded(xc, 1.77, w, h, r)]

            aperture = door(0.695, 0.324, 0.051, 1.008)
            if glazing:
                face(m, aperture, (0, side, 0), GLASS)
                continue
            ring(
                m,
                door(0.92, 0.564, 0.041, 0.987),
                door(0.831, 0.476, 0.064, 1.015),
                (0, side, 0),
                body_paint,
            )
            ring(m, door(0.831, 0.476, 0.064, 1.015), door(0.755, 0.375, 0.061, 1.039), (0, side, 0), EDGE)
            ring(m, door(0.755, 0.375, 0.061, 1.039), door(0.719, 0.348, 0.056, 1.037), (0, side, 0), SAND)
            ring(m, door(0.719, 0.348, 0.056, 1.037), aperture, (0, side, 0), RUBBER)
            # Outer lower door sheet is recessed into a stepped perimeter.
            pts = [
                (xc + 0.452, 1.494),
                (xc - 0.452, 1.494),
                (xc - 0.452, 1.006),
                (xc - 0.343, 0.916),
                (xc + 0.376, 0.916),
                (xc + 0.452, 0.973),
            ]
            panel(m, [(x, side * 0.985, z) for x, z in pts], (0, -side * 0.053, 0), body_paint)
            line(
                m,
                [
                    (xc - 0.455, side * 0.992, 1.97),
                    (xc - 0.455, side * 0.992, 1.013),
                    (xc - 0.35, side * 0.992, 0.909),
                    (xc + 0.38, side * 0.992, 0.909),
                ],
                0.014,
                SEAM,
            )
            for z in (1.126, 1.436):
                m.box((xc + 0.438, side * 1.001, z), (0.106, 0.031, 0.057), 0.009, EDGE)
                m.beam(
                    (xc + 0.444, side * 1.024, z - 0.043),
                    (xc + 0.444, side * 1.024, z + 0.043),
                    0.024,
                    HARDWARE,
                )
            m.box((xc - 0.299, side * 1.003, 1.431), (0.110, 0.032, 0.047), 0.011, SEAM)
            line(
                m,
                [
                    (xc - 0.35, side * 1.018, 1.434),
                    (xc - 0.34, side * 1.049, 1.443),
                    (xc - 0.249, side * 1.049, 1.443),
                    (xc - 0.243, side * 1.018, 1.432),
                ],
                0.021,
                HARDWARE,
            )
            for j in range(6):
                x = xc - 0.276 + 0.111 * j
                m.beam((x, side * 0.986, 0.955), (x, side * 0.996, 0.955), 0.016, HARDWARE, 6)
        if glazing:
            continue
        # A-pillar, sill and roof rail tie the four armored doors to the shell.
        panel(
            m,
            [
                (0.839, side * 0.951, 1.496),
                (0.687, side * 0.929, 2.118),
                (0.594, side * 0.979, 2.084),
                (0.583, side * 0.987, 1.493),
            ],
            (0, -side * 0.08, 0),
            TOP,
        )
        m.box((-0.37, side * 0.94, 2.079), (1.98, 0.092, 0.083), 0.017, body_paint)
        m.box((-0.364, side * 0.955, 1.25), (2.04, 0.052, 0.493), 0.016, DIRT)
        m.box((-0.367, side * 0.958, 0.89), (1.99, 0.081, 0.094), 0.018, body_paint)
        m.box((-0.37, side * 0.955, 1.78), (0.051, 0.059, 0.59), 0.011, EDGE)
        line(
            m,
            [(0.701, side * 0.963, 1.496), (0.648, side * 1.24, 1.489), (0.558, side * 1.247, 1.575)],
            0.024,
            STEEL,
        )
        line(
            m,
            [(0.693, side * 0.949, 1.696), (0.648, side * 1.242, 1.687), (0.558, side * 1.247, 1.646)],
            0.018,
            STEEL,
        )
        m.box((0.566, side * 1.24, 1.65), (0.069, 0.177, 0.257), 0.028, RUBBER)
        m.box((0.528, side * 1.24, 1.65), (0.012, 0.149, 0.229), 0.010, GLASS_EDGE)
        # Pressed lower sill and its return around the door bottoms.
        rocker = [
            (0.78, 0.920),
            (0.73, 0.737),
            (0.58, 0.696),
            (-0.92, 0.696),
            (-1.07, 0.800),
            (-1.12, 0.920),
        ]
        panel(m, [(x, side * 0.991, z) for x, z in rocker], (0, -side * 0.076, 0), body_paint)
        line(
            m,
            [(0.66, side * 0.991, 0.744), (0.565, side * 1.002, 0.721), (-0.92, side * 1.002, 0.721)],
            0.018,
            EDGE,
        )
        # Folding mirror guard, separate from the dark glass and mirror housing.
        outline = [(0.536, side * y, z) for y, z in rounded(1.24, 1.65, 0.213, 0.297, 0.038)]
        line(m, outline + outline[:1], 0.014, STEEL, 7)
        # Rear wheel opening is cut into the quarter panel.
        upper = [(-2.24, 1.52), (-2.10, 1.62), (-1.85, 1.77), (-1.59, 1.92), (-1.37, 2.07)]
        lower = [(-2.24, 0.80), (-2.10, 0.915), (-1.85, 1.074), (-1.59, 1.137), (-1.37, 1.109)]
        for i in range(4):
            a, b = upper[i : i + 2]
            c, d = lower[i : i + 2]
            panel(
                m,
                [
                    (a[0], side * 0.933, a[1]),
                    (b[0], side * 0.933, b[1]),
                    (d[0], side * 1.084, d[1]),
                    (c[0], side * 1.084, c[1]),
                ],
                (0, -side * 0.085, 0),
                body_paint,
            )
        panel(
            m,
            [
                (-2.22, side * 1.012, 1.423),
                (-1.46, side * 1.012, 1.505),
                (-1.46, side * 1.026, 1.355),
                (-2.22, side * 1.026, 1.278),
            ],
            (0, -side * 0.02, 0),
            DARK,
        )
        for j in range(3):
            m.box((-2.12 + j * 0.232, side * 1.034, 1.386 + j * 0.025), (0.012, 0.019, 0.125), 0.003, EDGE)
        m.box((-2.136, side * 0.981, 0.665), (0.047, 0.284, 0.416), 0.014, RUBBER)
        m.beam((-2.08, side * 0.833, 1.545), (-2.08, side * 0.833, 1.717), 0.064, STEEL)
        m.beam((-2.08, side * 0.833, 1.717), (-2.146, side * 0.854, 2.96), 0.011, DARK)
    if glazing:
        return
    # Roof sheet, interleaved joints, cowl and rear hatch.
    panel(
        m,
        [(0.692, -0.948, 2.124), (0.692, 0.948, 2.124), (-1.373, 0.948, 2.124), (-1.373, -0.948, 2.124)],
        (0, 0, -0.046),
        TOP,
    )
    for s in (-1, 1):
        panel(
            m,
            [
                (0.692, s * 0.948, 2.124),
                (-1.373, s * 0.948, 2.124),
                (-1.354, s * 1.002, 2.057),
                (0.613, s * 1.002, 2.057),
            ],
            (0, -s * 0.025, -0.008),
            body_paint,
        )
    m.box((0.821, 0, 1.516), (0.20, 1.871, 0.081), 0.019, body_paint)
    panel(
        m,
        [(-2.27, -0.932, 1.521), (-2.27, 0.932, 1.521), (-1.372, 0.945, 2.121), (-1.372, -0.945, 2.121)],
        (0, 0, -0.067),
        body_paint,
    )
    m.box((-2.208, 0, 1.172), (0.133, 1.872, 0.641), 0.034, body_paint)
    for s in (-1, 1):
        m.box((-2.28, s * 0.849, 1.103), (0.035, 0.131, 0.087), 0.014, RED)
    # Raised air intake beside the passenger windshield.
    m.beam((0.939, 0.817, 1.463), (0.939, 0.817, 2.094), 0.131, SAND, 32)
    m.beam((0.939, 0.817, 2.091), (0.939, 0.817, 2.12), 0.167, EDGE, 32)
    m.ellipsoid((0.939, 0.817, 2.126), (0.189, 0.177, 0.051), TOP, 7, 24)
    # Shadowed interior with dashboard, seats, steering rim and door linings.
    m.box((-0.26, 0, 0.979), (2.53, 1.81, 0.147), 0.04, DARK)
    m.box((0.693, 0, 1.451), (0.291, 1.74, 0.172), 0.043, paint("514f40", 0.85))
    for y in (-0.491, 0.491):
        for x in (0.05, -0.91):
            m.box((x, y, 1.217), (0.452, 0.434, 0.13), 0.05, DIRT)
            m.box((x - 0.18, y, 1.459), (0.108, 0.419, 0.465), 0.042, paint("67634d", 0.91), -8)
    a = [
        (
            0.349 + 0.032 * cos(i * pi / 16),
            -0.491 + 0.163 * sin(i * pi / 16),
            1.496 + 0.14 * cos(i * pi / 16),
        )
        for i in range(33)
    ]
    line(m, a, 0.025, DARK)
    for i in (0, 11, 21):
        m.beam((0.349, -0.491, 1.496), a[i], 0.016, STEEL)


def hull():
    m = Model()
    m.box((-0.025, 0, 0.673), (4.21, 0.902, 0.237), 0.044, DARK)
    m.box((-0.066, 0, 0.899), (4.10, 1.518, 0.275), 0.042, body_paint)
    m.box((-2.26, 0, 0.792), (0.199, 1.88, 0.121), 0.022, DARK)
    nose(m)
    cab(m)
    return m


def glass():
    m = Model()
    cab(m, glazing=True)
    return m


def wheel():
    m = Model()

    def radial(y, r, a):
        return (r * cos(a), y, r * sin(a))

    # Continuous tire carcass and dished steel wheel. The exterior faces +Y.
    profile = [
        (-0.169, 0.277),
        (-0.186, 0.356),
        (-0.185, 0.425),
        (-0.166, 0.464),
        (-0.127, 0.487),
        (-0.079, 0.494),
        (0.079, 0.494),
        (0.127, 0.487),
        (0.166, 0.464),
        (0.185, 0.425),
        (0.192, 0.373),
        (0.184, 0.306),
        (0.171, 0.279),
    ]
    rows = []
    for i, (y, r) in enumerate(profile):
        lo, hi = profile[max(0, i - 1)], profile[min(len(profile) - 1, i + 1)]
        dy, dr = hi[0] - lo[0], hi[1] - lo[1]
        rows.append(
            [
                m.vertex(
                    radial(y, r, a * pi / 48),
                    normalise((dy * cos(a * pi / 48), -dr, dy * sin(a * pi / 48))),
                    RUBBER,
                )
                for a in range(97)
            ]
        )
    m.grid(rows)
    # Offset chevron blocks wrap over each shoulder and break up the tire silhouette.
    for i in range(42):
        for s in (-1, 1):
            a = (i + (0.47 if s < 0 else 0)) * 2 * pi / 42
            bands = [
                (0.004, 0.508, 0),
                (0.061, 0.510, 0.027),
                (0.111, 0.503, 0.053),
                (0.151, 0.486, 0.036),
                (0.178, 0.455, 0.011),
            ]
            for (ya, ra, aa), (yb, rb, ab) in zip(bands, bands[1:]):
                pts = [
                    radial(s * ya, ra, a + aa - 0.050),
                    radial(s * ya, ra, a + aa + 0.050),
                    radial(s * yb, rb, a + ab + 0.048),
                    radial(s * yb, rb, a + ab - 0.048),
                ]
                panel(m, pts, (-0.020 * cos(a), -s * 0.005, -0.020 * sin(a)), TREAD, RUBBER)

    rim = paint("5d594a", 0.61)

    def circle(y, r):
        return [radial(y, r, i * pi / 48) for i in range(96)]

    for (y, r), (yy, rr), col in [
        ((0.184, 0.307), (0.191, 0.302), RUBBER),
        ((0.191, 0.302), (0.182, 0.295), TREAD),
        ((0.172, 0.282), (0.188, 0.279), STEEL),
        ((0.188, 0.279), (0.194, 0.271), HARDWARE),
        ((0.194, 0.271), (0.173, 0.258), rim),
        ((0.173, 0.258), (0.142, 0.232), rim),
        ((0.142, 0.232), (0.132, 0.217), DIRT),
        ((0.132, 0.217), (0.135, 0.181), rim),
        ((0.135, 0.181), (0.175, 0.146), rim),
        ((0.175, 0.146), (0.181, 0.103), STEEL),
        ((0.181, 0.103), (0.216, 0.090), rim),
    ]:
        ring(m, circle(y, r), circle(yy, rr), (0, 1, 0), col)
    m.beam((0, -0.176, 0), (0, 0.109, 0), 0.555, DARK, 48)
    m.beam((0, 0.211, 0), (0, 0.236, 0), 0.164, STEEL, 12)
    for i in range(12):
        a = (i + 0.5) * pi / 6
        x, z = 0.199 * cos(a), 0.199 * sin(a)
        m.beam((x, 0.131, z), (x, 0.140, z), 0.043, DARK, 14)
    for n, r, y, w in [(8, 0.133, 0.18, 0.033), (18, 0.255, 0.178, 0.019)]:
        for i in range(n):
            x, z = r * cos(2 * pi * i / n), r * sin(2 * pi * i / n)
            m.beam((x, y - 0.008, z), (x, y + 0.012, z), w, HARDWARE, 6)
    return m


def shield_point(side, u, z, depth=0):
    return (0.673 - 0.39 * u + 0.109 * z + depth, side * u, z)


def vision_outline(side, width, height, depth):
    # The seven corners correspond to the seven sectors of the tapered wing.
    uv = [(-1, -1), (0, -1), (1, -1), (1, 0.72), (0.86, 1), (-0.86, 1), (-1, 0.72)]
    return [shield_point(side, 0.389 + u * width / 2, 0.130 + v * height / 2, depth) for u, v in uv]


def turret_glass():
    m = Model()
    for side in (-1, 1):
        face(m, vision_outline(side, 0.244, 0.146, -0.012), normalise((1, side * 0.39, -0.109)), GLASS)
    return m


def cupola():
    m = Model()
    # The recessed dark center suggests the open hatch from the RTS camera.
    m.beam((0, 0, -0.372), (0, 0, -0.318), 1.29, SEAM, 64)
    m.beam((0, 0, -0.317), (0, 0, -0.265), 1.24, EDGE, 64)
    m.beam((0, 0, -0.267), (0, 0, -0.259), 0.99, DARK, 64)
    for i in range(20):
        a = i * pi / 10
        x, y = 0.572 * cos(a), 0.572 * sin(a)
        m.beam((x, y, -0.267), (x, y, -0.252), 0.024, HARDWARE, 6)

    # Separate rear wrap, flat side cheeks and forward wings leave breaks in the skyline.
    for side in (-1, 1):

        def side_point(x, z):
            return (x, side * (0.488 + 0.20 * (z + 0.28)), z)

        outline = [
            (-0.675, -0.201),
            (-0.554, -0.277),
            (0.202, -0.277),
            (0.388, -0.018),
            (0.331, 0.073),
            (0.157, 0.071),
            (0.052, 0.237),
            (-0.619, 0.278),
        ]
        cheek = [side_point(x, z) for x, z in outline]
        # Split at the step so the recessed corner stays open.
        for indices in ((0, 1, 2, 5, 6, 7), (2, 3, 4, 5)):
            panel(m, [cheek[i] for i in indices], (0, -side * 0.025, 0), SAND, EDGE)
        line(m, [cheek[5], cheek[6], cheek[7], cheek[0]], 0.011, EDGE, 6)
        for x, z in ((-0.558, 0.211), (-0.542, -0.14), (-0.274, -0.208), (0.137, -0.208), (0.209, -0.054)):
            px, py, pz = side_point(x, z)
            m.beam((px, py, pz), (px, py + side * 0.015, pz), 0.029, HARDWARE, 6)

        rear = [
            (-0.675, side * 0.503, -0.201),
            (-0.737, side * 0.305, -0.22),
            (-0.779, side * 0.337, 0.265),
            (-0.619, side * 0.60, 0.278),
        ]
        panel(m, rear, (0.020, -side * 0.019, 0), SAND, EDGE)

        # The forward shield folds back at the outer corner. Its small glazed
        # insert has a continuous frame on both faces, visible from above.
        wing = [
            (0.145, -0.152),
            (0.342, -0.196),
            (0.580, -0.060),
            (0.580, 0.230),
            (0.512, 0.287),
            (0.259, 0.287),
            (0.147, 0.183),
        ]
        outside = [shield_point(side, u, z) for u, z in wing]
        opening = vision_outline(side, 0.256, 0.157, 0)
        for i, a in enumerate(outside):
            j = (i + 1) % len(outside)
            panel(m, [a, outside[j], opening[j], opening[i]], (-0.030, 0, 0), TOP, EDGE)
        for depth, normal in ((0.003, (1, side * 0.39, -0.109)), (-0.033, (-1, -side * 0.39, 0.109))):
            ring(
                m,
                vision_outline(side, 0.286, 0.184, depth),
                vision_outline(side, 0.234, 0.141, depth),
                normalise(normal),
                SEAM,
            )
        # Keep the shield visibly tied to the ring at shallow camera angles.
        m.beam((0.311, side * 0.260, -0.247), (0.541, side * 0.309, -0.123), 0.060, EDGE, 8)
        for u, z in ((0.234, -0.084), (0.480, -0.028), (0.533, 0.236), (0.258, 0.234)):
            p = shield_point(side, u, z)
            m.beam(p, (p[0] + 0.014, p[1], p[2]), 0.024, HARDWARE, 6)
        # Under the prop, an open olive silhouette separates the receiver and shield.
        panel(
            m,
            [
                (0.02, side * 0.138, -0.110),
                (0.26, side * 0.138, -0.165),
                (0.53, side * 0.138, 0.064),
                (0.51, side * 0.138, 0.125),
                (0.392, side * 0.138, 0.100),
                (0.208, side * 0.138, -0.024),
            ],
            (0, -side * 0.024, 0),
            OLIVE,
            DIRT,
        )
    panel(
        m,
        [(-0.736, -0.305, -0.22), (-0.736, 0.305, -0.22), (-0.778, 0.337, 0.265), (-0.778, -0.337, 0.265)],
        (0.026, 0, 0),
        SAND,
        EDGE,
    )
    m.beam((0.236, 0, -0.266), (0.236, 0, -0.109), 0.130, STEEL, 24)
    # Ribbed olive side box, with a folded lip and a strapped tray.
    m.box((0.228, -0.302, 0.006), (0.393, 0.253, 0.230), 0.016, OLIVE)
    m.box((0.228, -0.302, 0.126), (0.411, 0.266, 0.023), 0.006, RIB)
    m.box((0.228, -0.302, -0.118), (0.421, 0.283, 0.026), 0.005, STEEL)
    for x in (0.075, 0.382):
        m.box((x, -0.435, 0.004), (0.031, 0.013, 0.206), 0.006, RIB)
    line(m, [(0.087, -0.437, -0.082), (0.36, -0.437, 0.087)], 0.019, RIB, 6)
    line(m, [(0.087, -0.437, 0.087), (0.36, -0.437, -0.082)], 0.019, RIB, 6)
    line(
        m,
        [(0.163, -0.303, 0.138), (0.17, -0.303, 0.153), (0.284, -0.303, 0.153), (0.291, -0.303, 0.138)],
        0.012,
        STEEL,
    )
    return m


def launcher():
    m = Model()
    graphite = paint("393c3e", 0.60)
    rubbed = paint("555859", 0.47)
    shadow = paint("191c1c", 0.79)

    # Cross sections shape the visible casting and the pitched, overhanging cover.
    def casing(stations, color):
        rows = []
        for x, width, low, high in stations:
            chamfer = 0.018
            rows.append(
                [
                    (x, y, z)
                    for y, z in (
                        (-width + chamfer, low),
                        (width - chamfer, low),
                        (width, low + chamfer),
                        (width, high - chamfer),
                        (width - chamfer, high),
                        (-width + chamfer, high),
                        (-width, high - chamfer),
                        (-width, low + chamfer),
                    )
                ]
            )
        face(m, rows[0], (-1, 0, 0), color)
        for a, b in zip(rows, rows[1:]):
            for i in range(8):
                j = (i + 1) % 8
                n = normalise(cross(subtract(a[j], a[i]), subtract(b[i], a[i])))
                face(m, [a[i], a[j], b[j], b[i]], n, color)
        face(m, rows[-1], (1, 0, 0), color)

    casing(
        [
            (-0.200, 0.088, -0.082, 0.077),
            (-0.157, 0.104, -0.100, 0.087),
            (0.273, 0.103, -0.100, 0.090),
            (0.364, 0.090, -0.067, 0.080),
            (0.398, 0.083, -0.044, 0.065),
        ],
        graphite,
    )
    casing(
        [(-0.162, 0.102, 0.083, 0.163), (-0.120, 0.111, 0.083, 0.170), (0.052, 0.110, 0.085, 0.166)], STEEL
    )
    casing(
        [
            (0.055, 0.115, 0.086, 0.141),
            (0.112, 0.116, 0.088, 0.147),
            (0.311, 0.116, 0.094, 0.187),
            (0.382, 0.106, 0.096, 0.161),
            (0.407, 0.096, 0.094, 0.132),
        ],
        graphite,
    )
    for side in (-1, 1):
        # Long dark recess and its two highlights make the receiver readable in profile.
        m.box((0.033, side * 0.104, -0.019), (0.397, 0.012, 0.056), 0.006, shadow)
        m.beam((-0.158, side * 0.115, -0.055), (0.261, side * 0.115, -0.055), 0.026, STEEL, 14)
        m.beam((-0.147, side * 0.113, 0.019), (0.241, side * 0.113, 0.019), 0.015, rubbed, 12)
        for x, z in ((-0.124, 0.131), (-0.039, 0.134), (0.289, 0.126), (0.354, 0.125)):
            m.beam((x, side * 0.111, z), (x, side * 0.120, z), 0.018, shadow, 12)
        m.box((-0.205, side * 0.102, -0.006), (0.061, 0.031, 0.118), 0.012, STEEL)
        line(
            m,
            [(-0.188, side * 0.098, 0.069), (-0.263, side * 0.113, 0.080), (-0.281, side * 0.116, 0.050)],
            0.022,
            graphite,
        )
        m.beam((-0.281, side * 0.116, 0.058), (-0.286, side * 0.116, -0.065), 0.040, RUBBER, 16)
        line(
            m,
            [(-0.286, side * 0.116, -0.061), (-0.26, side * 0.110, -0.093), (-0.198, side * 0.099, -0.076)],
            0.019,
            STEEL,
        )
    m.box((-0.081, 0, 0.179), (0.123, 0.091, 0.029), 0.009, DARK)
    # A little open sight outline against the sky, with a broad base.
    line(
        m,
        [(-0.125, -0.029, 0.183), (-0.131, -0.029, 0.233), (-0.131, 0.029, 0.233), (-0.125, 0.029, 0.183)],
        0.011,
        graphite,
        8,
    )
    # A long plain section between the two collars is distinctive at RTS scale.
    for start, end, width, col in (
        (0.368, 0.459, 0.102, graphite),
        (0.454, 0.557, 0.078, STEEL),
        (0.552, 0.805, 0.065, graphite),
        (0.797, 0.905, 0.081, STEEL),
    ):
        m.beam((start, 0, 0), (end, 0, 0), width, col, 32)
    m.beam((0.905, 0, 0), (0.908, 0, 0), 0.065, shadow, 32)
    for i in range(6):
        a = i * pi / 3
        n = (0, cos(a), sin(a))
        patch = [
            (x, 0.0409 * cos(a) - v * sin(a), 0.0409 * sin(a) + v * cos(a))
            for x, v in rounded(0.860, 0, 0.061, 0.012, 0.005, 3)
        ]
        face(m, patch, n, shadow)
    return m


if __name__ == "__main__":
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, build in (
        ("Hull", hull),
        ("Glass", glass),
        ("Wheel", wheel),
        ("Cupola", cupola),
        ("CupolaGlass", turret_glass),
        ("MK19", launcher),
    ):
        build().export(f"SM_Humvee{name}", OUTPUT, include_tangents=True)
