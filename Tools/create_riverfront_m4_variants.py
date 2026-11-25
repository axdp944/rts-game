"""Export four cosmetic US carbine props using Riverfront's existing mesh format."""
from math import cos, pi, sin
from create_riverfront_squad_models import Model, cross, normalise, paint, subtract, OUTPUT

ANODIZED = paint("393d3f", .46)
PARKERIZED = paint("303538", .52)
EDGE = paint("666d70", .39)
BLACK = paint("323535", .73)
RUBBER = paint("282b2a", .86)
COYOTE = paint("847459", .72)
TAN_METAL = paint("918267", .47)
MAGAZINE = paint("505556", .49)
LENS = paint("36544f", .19)
DEEP = paint("161b1c", .69)

VARIANTS = ("ACOG", "Holo", "RedDot", "Iron")


def facet(mesh, points, color, normal=None):
    normal = normal or normalise(cross(subtract(points[1], points[0]), subtract(points[2], points[0])))
    ids = [mesh.vertex(p, normal, color) for p in points]
    for i in range(1, len(ids) - 1):
        mesh.tri(ids[0], ids[i], ids[i + 1])


def plate(mesh, outline, depth, color, bevel=.002, center=0, opening=None):
    """Loft a convex side profile or a ring around a visible opening."""
    cx = sum(x for x, _ in outline) / len(outline)
    cz = sum(z for _, z in outline) / len(outline)
    facing = [(x + (cx - x) * bevel, z + (cz - z) * bevel) for x, z in outline]
    inset = depth * .5
    lip = depth * .35
    layer = lambda shape, y: [(x, center + y, z) for x, z in shape]
    for side in (-1, 1):
        outer, inner = layer(facing, inset * side), layer(outline, lip * side)
        middle = layer(outline, -lip * side)
        cutout = layer(opening, inset * side) if opening else None
        if cutout is None:
            facet(mesh, outer, color, (0, side, 0))
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            dx = outline[j][0] - outline[i][0]
            dz = outline[j][1] - outline[i][1]
            outward = normalise((-dz, 0, dx))
            facet(mesh, [outer[i], inner[i], inner[j], outer[j]], color,
                  normalise((outward[0], side*.55, outward[2])))
            if side > 0:
                facet(mesh, [inner[i], middle[i], middle[j], inner[j]], color, outward)
            if cutout:
                facet(mesh, [outer[i], outer[j], cutout[j], cutout[i]], color, (0, side, 0))
                if side > 0:
                    other = layer(opening, -inset)
                    facet(mesh, [cutout[i], cutout[j], other[j], other[i]], color)


def axial(mesh, sections, color, y=0, z=0, sides=20):
    rows = []
    for x, r in sections:
        row = []
        for step in range(sides + 1):
            angle = 2 * pi * step / sides
            c, s = cos(angle), sin(angle)
            row.append(mesh.vertex((x, y + r*c, z + r*s), (0, c, s), color))
        rows.append(row)
    mesh.grid(rows)
    # Endcaps get their own normals for the front face of the prop.
    for (x, r), sign in ((sections[0], -1), (sections[-1], 1)):
        points = [(x, y+r*cos(2*pi*k/sides), z+r*sin(2*pi*k/sides)) for k in range(sides)]
        facet(mesh, points, color, (sign, 0, 0))


def rail(mesh, start, end, height):
    mesh.box(((start+end)/2, 0, height-.003), (end-start, .027, .010), .0015, PARKERIZED)
    count = max(2, round((end-start)/.011))
    for i in range(count):
        x = start + (i+.5)*(end-start)/count
        mesh.box((x, 0, height+.002), (.007, .034, .006), .0012, ANODIZED)


def magazine(mesh, polymer):
    def offset(z):
        return .018*((z+.051)/.151)**2
    color = BLACK if polymer else MAGAZINE
    edge = BLACK if polymer else paint("747773", .43)
    for side in (-1, 1):
        rows = []
        for n in range(14):
            z = -.049 - n*.0116
            x = .025+offset(z)
            row = []
            for dx, width in [(-.029,.011),(-.024,.014),(-.018,.015),(-.012,.013),(-.006,.015),
                              (0,.015),(.006,.013),(.012,.015),(.019,.015),(.025,.011)]:
                row.append(mesh.vertex((x+dx, side*width, z), normalise((dx*19,side,.05)), color))
            rows.append(row)
        mesh.grid(rows)
        for dx in (-.018,.003,.020):
            for n in range(12):
                a, b = -.056-n*.012, -.068-n*.012
                mesh.beam((.025+dx+offset(a),side*.014,a),(.025+dx+offset(b),side*.014,b),.0035,edge,7)
    for dx in (-.027,.024):
        rows = []
        for n in range(14):
            z = -.049-n*.0116
            rows.append([mesh.vertex((.025+dx+offset(z),side*.012,z), (1 if dx>0 else -1,0,0), color) for side in (-1,1)])
        mesh.grid(rows)
    mesh.box((.025+offset(-.198),0,-.198),(.057,.033,.010),.003, color, -10)


def furniture(mesh, tan, open_rail, foregrip):
    color = COYOTE if tan else BLACK
    axial(mesh, [(-.356,.014),(-.165,.014)], PARKERIZED, z=.013)
    stock = [(-.379,.037),(-.227,.037),(-.221,.009),(-.286,-.034),(-.373,-.074)]
    cutout = [(-.356,.002),(-.267,.002),(-.269,-.004),(-.298,-.025),(-.355,-.050)]
    plate(mesh, stock, .047, color, .12, opening=cutout)
    mesh.box((-.374,0,-.017),(.013,.052,.119),.005,RUBBER,-4)
    for x in (-.349,-.325,-.301,-.277,-.253):
        for s in (-1,1):
            mesh.box((x,s*.023,.017),(.017,.002,.004),.0007,DEEP)
    grip = [(-.136,-.043),(-.102,-.042),(-.102,-.072),(-.141,-.146),(-.176,-.130),(-.148,-.078)]
    plate(mesh, grip, .027, color, .11)
    for side in (-1,1):
        plate(mesh, [(-.140,-.073),(-.114,-.071),(-.144,-.128),(-.164,-.121)],
              .0015, RUBBER if not tan else COYOTE, .08, center=side*.014)
    if open_rail:
        axial(mesh, [(.048,.024),(.229,.021)], PARKERIZED, sides=12)
        rail(mesh,.054,.227,.037)
        rail(mesh,.054,.227,-.028)
        for side in (-1,1):
            for i in range(13):
                mesh.box((.058+i*.013,side*.030,.001),(.007,.010,.032),.0023,TAN_METAL if tan and i%3 != 0 else ANODIZED)
    else:
        axial(mesh, [(.042,.033),(.071,.034),(.206,.029),(.228,.026)], color, sides=16)
        for i in range(13):
            x = .055+i*.013
            radius = .035-i*.00059
            axial(mesh, [(x,radius-.001),(x+.002,radius),(x+.005,radius),(x+.007,radius-.002)], color, sides=14)
    if foregrip:
        mesh.box((.122,0,-.034),(.034,.043,.013),.004,color)
        mesh.loft([(-.109,.121,.015,.015),(-.104,.121,.017,.017),(-.070,.122,.015,.016),
                   (-.044,.124,.020,.018),(-.038,.124,.020,.018)], color, 16)
        for z in (-.101,-.094,-.087):
            mesh.beam((.122,0,z-.002),(.122,0,z+.001),.035, color, 14)


def optic(mesh, variant):
    if variant == "Iron":
        mesh.box((-.145,0,.045),(.036,.034,.017),.003,BLACK)
        plate(mesh,[(-.152,.048),(-.137,.050),(-.132,.074),(-.150,.077)],.015,ANODIZED,.13)
        return
    mesh.box((-.071,0,.045),(.115,.041,.015),.003,PARKERIZED)
    if variant == "ACOG":
        axial(mesh, [(-.147,.014),(-.117,.014),(-.105,.017),(-.080,.017),(-.033,.022),(-.016,.022)], BLACK,z=.078)
        plate(mesh,[(-.096,.090),(-.010,.108),(-.015,.093),(-.047,.075),(-.099,.072)], .041,ANODIZED,.09)
        mesh.beam((-.097,0,.098),(-.097,0,.105),.016,EDGE)
        mesh.beam((-.080,-.022,.079),(-.080,-.028,.079),.023,PARKERIZED)
        axial(mesh,[(-.148,.010),(-.147,.010)], LENS,z=.078)
        axial(mesh,[(-.0155,.015),(-.015,.015)], LENS,z=.078)
    elif variant == "RedDot":
        mesh.box((-.071,0,.058),(.036,.029,.023),.005,BLACK)
        axial(mesh,[(-.129,.018),(-.123,.021),(-.111,.021),(-.102,.017),(-.053,.017),(-.045,.019),(-.032,.019)],
              ANODIZED,z=.083)
        axial(mesh,[(-.0315,.014),(-.031,.014)],LENS,z=.083)
        axial(mesh,[(-.130,.014),(-.1295,.014)],LENS,z=.083)
        mesh.beam((-.066,-.016,.088),(-.066,-.026,.088),.015,BLACK)
    else:
        mesh.box((-.058,0,.056),(.071,.046,.030),.005,BLACK)
        # The open underside of the hood and the pane are separate surfaces.
        mesh.box((-.084,0,.120),(.050,.050,.009),.004,TAN_METAL)
        for side in (-1,1):
            plate(mesh,[(-.113,.067),(-.060,.066),(-.061,.100),(-.071,.124),(-.101,.124),(-.112,.110)],
                  .0065,TAN_METAL,.075,center=side*.022)
        mesh.box((-.093,0,.097),(.0018,.036,.039),.0007,LENS,-8)
        mesh.box((-.051,0,.069),(.044,.043,.022),.006,TAN_METAL)
        for z in (.065,.078):
            mesh.beam((-.024,-.024,z),(-.024,-.027,z),.009,BLACK)


def build(variant):
    mesh = Model()
    is_tan = variant == "Holo"
    furniture(mesh,is_tan,variant != "Iron",variant in ("ACOG","Holo"))
    axial(mesh, [(.039,.016),(.24,.012),(.258,.012),(.266,.009),(.301,.009),
                 (.308,.010),(.354,.010),(.363,.013),(.394,.013)], PARKERIZED,z=.002)
    axial(mesh,[(.392,.007),(.3944,.007)],DEEP,z=.002)
    for x in (.367,.371):
        axial(mesh,[(x,.014),(x+.0018,.014)],EDGE,z=.002)
    plate(mesh,[(-.175,.026),(-.149,.036),(.042,.036),(.051,.004),(.035,-.021),(-.157,-.020),(-.176,-.005)],
          .038,ANODIZED,.085)
    plate(mesh,[(-.174,-.014),(.039,-.012),(.043,-.066),(.001,-.076),(-.048,-.072),
                (-.071,-.045),(-.138,-.043),(-.174,-.032)],.034,PARKERIZED,.09)
    mesh.box((.018,0,-.051),(.067,.041,.055),.004,ANODIZED,-7)
    mesh.box((-.030,-.020,.011),(.099,.005,.023),.003,DEEP)
    mesh.box((-.028,-.023,.009),(.093,.004,.017),.002,ANODIZED)
    mesh.box((-.020,-.026,.005),(.025,.003,.005),.0013,EDGE)
    mesh.box((-.139,-.019,.004),(.037,.016,.019),.004,PARKERIZED,-12)
    for side in (-1,1):
        for x,z in [(-.154,-.022),(-.116,-.028),(-.060,-.034),(.040,-.014)]:
            mesh.beam((x,side*.018,z),(x,side*.022,z),.008,EDGE,12)
    plate(mesh,[(-.107,-.045),(-.010,-.050),(-.009,-.081),(-.098,-.084)],
          .017,PARKERIZED,.08, opening=[(-.096,-.050),(-.023,-.054),(-.021,-.076),(-.090,-.078)])
    rail(mesh,-.148,.039,.035)
    plate(mesh,[(.223,.012),(.267,.009),(.264,.072),(.252,.077)],.021,PARKERIZED,.09,
          opening=[(.236,.021),(.257,.023),(.257,.057),(.252,.061)])
    mesh.box((.257,0,.071),(.007,.011,.012),.0015,BLACK)
    optic(mesh,variant)
    magazine(mesh,variant in ("Holo","RedDot"))
    if variant in ("Holo","ACOG"):
        color = TAN_METAL if is_tan else ANODIZED
        mesh.box((.177,0,.053),(.068,.041,.027),.005,color)
        mesh.box((.187,0,.069),(.041,.036,.007),.002,color)
        for y in (-.012,.011):
            axial(mesh,[(.201,.007),(.216,.007)],color,y,.055,14)
            axial(mesh,[(.216,.004),(.217,.004)],DEEP,y,.055,12)
    return mesh


if __name__ == "__main__":
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for variant in VARIANTS:
        build(variant).export(f"SM_USM4_{variant}", OUTPUT, include_tangents=True)
