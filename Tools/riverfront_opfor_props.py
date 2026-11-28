"""Exterior-only meshes for the Riverfront OPFOR equipment library."""
import math

import bpy
import numpy as np

import riverfront_art_geometry as art


def materials():
    palette = {
        "steel": ("Blued steel", (.085, .091, .095), .58, .38),
        "edge": ("Worn graphite", (.136, .142, .144), .58, .40),
        "dark": ("Dark inserts", (.021, .022, .020), .1, .63),
        "rubber": ("Rubber and sling", (.039, .036, .029), .0, .84),
        "olive": ("Olive enamel", (.139, .156, .075), .32, .51),
        "canvas": ("Olive canvas", (.165, .150, .081), .0, .90),
        "seams": ("Raised canvas seams", (.223, .197, .115), .0, .86),
        "strap": ("Canvas webbing", (.111, .103, .058), .0, .90),
        "brass": ("Dull brass accents", (.42, .274, .103), .48, .44),
        "copper": ("Copper accents", (.38, .165, .077), .51, .40),
        "lens": ("Smoked blue lens", (.063, .146, .156), .35, .24),
    }
    result = {key: art.material(*values) for key, values in palette.items()}
    size = 256
    v, u = np.mgrid[0:1:complex(size), 0:1:complex(size)]
    phase = v + .020*np.sin(6*u + 10*v) + .012*np.sin(16*u + 28*v)
    grain = np.sin(190*phase + 4*np.sin(21*phase)) + .38*np.sin(468*phase + 8*u)
    tone = .91 + .17*np.sin(22*phase) + .09*grain + .04*np.sin(91*u + 49*v)
    for key, name, color in (
        ("wood", "Oiled brown hardwood", (.271, .111, .048)),
        ("laminate", "Amber laminate", (.332, .154, .063)),
        ("shield", "Dark reddish wood", (.242, .082, .041)),
    ):
        material = result[key] = art.material(name, color, .0, .49)
        image = bpy.data.images.new(name + " grain", width=size, height=size, alpha=True, float_buffer=False)
        rgba = np.ones((size, size, 4), dtype="f4")
        rgba[:, :, :3] = np.clip(tone[:, :, None] * np.array(color), 0, 1)**(1/2.2)
        image.pixels.foreach_set(rgba.ravel())
        image.pack()
        tex = material.node_tree.nodes.new("ShaderNodeTexImage")
        tex.image = image
        material.node_tree.links.new(tex.outputs["Color"], material.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    return result


class Equipment:
    def __init__(self, palette):
        self.palette = palette

    def box(self, name, at, size, finish, rim=.002):
        return art.box(name, at, size, self.palette[finish], rim)

    def tube(self, name, a, b, radius, finish, tip=None, sides=16):
        return art.cylinder(name, a, b, radius, self.palette[finish], tip, sides=sides)

    def axial(self, name, a, b, radius, finish, tip=None, z=0, y=0):
        return self.tube(name, (a, y, z), (b, y, z), radius, finish, tip)

    def loft(self, name, sections, finish, rim=.002):
        return art.loft(name, sections, self.palette[finish], rim)

    def profile(self, name, outline, width, finish, y=0, rim=.002):
        belt = len(outline)
        vertices = [(x, y + side*width/2, z) for side in (-1, 1) for x, z in outline]
        faces = [tuple(range(belt)), tuple(range(belt, 2*belt))]
        faces += [(i, (i+1)%belt, (i+1)%belt+belt, i+belt) for i in range(belt)]
        return art.mesh(name, vertices, faces, self.palette[finish], rim)

    def line(self, name, points, radius, finish):
        art.line(name, points, radius, self.palette[finish])

    def mark(self, x, y, z, radius=.003):
        side = math.copysign(1, y)
        self.tube("Flush fastener", (x, y-side*.001, z), (x, y+side*.001, z), radius, "edge", sides=10)

    def shaped_stock(self, name, outer, inner, width, wood):
        count = len(outer)
        vertices = [(x, off*width/2, z) for outline in (outer, inner) for off in (-1, 1) for x, z in outline]
        faces = []
        for i in range(count):
            n = (i+1) % count
            faces.extend(((i, n, 2*count+n, 2*count+i), (count+i, 3*count+i, 3*count+n, count+n),
                          (i, count+i, count+n, n), (2*count+i, 2*count+n, 3*count+n, 3*count+i)))
        return art.mesh(name, vertices, faces, self.palette[wood], .004)

    def grip(self, x, upper_z, finish):
        outline = [(x+.024,upper_z),(x+.012,upper_z-.032),(x-.008,upper_z-.090),
                   (x-.025,upper_z-.093),(x-.046,upper_z-.077),(x-.021,upper_z-.001)]
        return self.profile("Shaped grip", outline, .031, finish, rim=.005)

    def guard(self, x, z):
        self.line("Visible guard silhouette", [(x+.030,0,z),(x+.025,0,z-.035),
                  (x+.005,0,z-.046),(x-.031,0,z-.039),(x-.037,0,z)], .0038, "steel")

    def front_sight(self, x, height=.051):
        support = [(x-.022,0.005),(x-.009,height*.64),(x-.005,height),
                   (x+.008,height),(x+.012,height*.68),(x+.015,0.005)]
        self.profile("Front sight silhouette", support, .024, "steel")
        self.tube("Sight hood edge", (x-.006, -.010, height-.009), (x+.008, -.010, height-.009), .009, "edge")

    def ak(self):
        self.loft("Receiver body", [(-.168,.020,-.051,.013),(-.144,.025,-.058,.016),(.105,.025,-.050,.022),(.122,.020,-.046,.020)], "steel")
        self.loft("Rounded top cover", [(-.164,.018,.008,.016),(-.141,.023,.008,.041),(.045,.024,.009,.043),(.080,.021,.012,.034)], "edge", .003)
        self.loft("Solid walnut stock", [(-.388,.017,-.099,-.015),(-.369,.022,-.097,-.009),(-.278,.024,-.065,.003),(-.214,.020,-.042,.009),(-.167,.017,-.043,.008)], "wood", .0035)
        self.loft("Stock heel cap", [(-.395,.017,-.099,-.014),(-.384,.019,-.102,-.012)], "steel")
        self.grip(-.112, -.048, "wood")
        self.guard(-.058, -.050)
        self.loft("Lower hardwood handguard", [(.116,.020,-.047,.000),(.132,.028,-.053,.005),(.228,.025,-.043,.004),(.256,.017,-.034,.000)], "wood", .0035)
        self.loft("Upper hardwood handguard", [(.119,.014,.008,.038),(.139,.020,.009,.046),(.217,.019,.010,.045),(.231,.015,.009,.036)], "wood", .003)
        self.axial("External barrel", .225,.446,.0095,"steel",.0078)
        self.axial("Upper barrel silhouette", .229,.327,.0105,"edge",.009,z=.024)
        self.axial("Muzzle end", .429,.454,.012,"edge",.010)
        self.front_sight(.414)
        self.box("Rear sight base", (.094,0,.041), (.046,.027,.015), "steel")
        outline=[(-.006,-.048),(.056,-.048),(.055,-.079),(.061,-.109),(.074,-.137),(.095,-.165),(.114,-.184),(.076,-.213),(.056,-.194),(.031,-.165),(.010,-.130),(.000,-.104)]
        self.profile("Curved box magazine", outline, .031, "steel", rim=.003)
        for side in (-1, 1):
            for dx in (0,.014,.028):
                self.line("Pressed magazine rib", [(x+dx,side*.016,z) for x,z in ((.013,-.065),(.020,-.112),(.042,-.152),(.072,-.184))], .0015, "edge")
            self.box("Shallow receiver inset", (.069,side*.024, -.028),(.067,.002,.021),"dark",.001)
            for x,z in ((-.138,-.036),(-.085,-.038),(-.010,-.033),(.099,-.021)):
                self.mark(x,side*.025,z)
        self.profile("Magazine floor edge",[(.067,-.199),(.105,-.173),(.117,-.186),(.078,-.216)],.036,"edge")

    def long_stock(self, wood):
        self.shaped_stock("Open wood shoulder stock",
            [(-.398,.006),(-.355,.019),(-.229,.017),(-.151,.006),(-.156,-.040),(-.188,-.076),(-.370,-.106),(-.402,-.093)],
            [(-.370,-.025),(-.351,-.015),(-.258,-.014),(-.211,-.025),(-.215,-.048),(-.246,-.060),(-.354,-.082),(-.373,-.068)],.040,wood)
        self.loft("Dark heel pad", [(-.410,.020,-.096,.002),(-.395,.022,-.102,.009)], "rubber", .004)

    def pkm(self):
        self.long_stock("wood")
        self.loft("Deep box receiver", [(-.176,.028,-.067,.030),(-.152,.033,-.074,.037),(.116,.032,-.075,.037),(.152,.024,-.061,.021)],"steel",.004)
        self.loft("Stamped feed cover",[(-.175,.018,.029,.039),(-.145,.032,.031,.055),(.042,.034,.031,.059),(.096,.027,.026,.048)],"edge",.004)
        self.grip(-.095,-.063,"wood")
        self.guard(-.039,-.067)
        self.axial("Tapered long barrel", .132,.629,.014,"steel",.009)
        self.axial("Front sleeve", .155,.239,.018,"steel",.014)
        self.axial("Narrow lower silhouette", .129,.414,.012,"edge",.010,z=-.033)
        self.axial("Slotted muzzle silhouette", .597,.663,.013,"steel",.010)
        self.front_sight(.576,.064)
        self.loft("Carry handle hinge",[(.122,.020,.008,.045),(.159,.016,.006,.048)],"steel")
        self.line("Raised handle frame",[(.141,.014,.045),(.162,.015,.083),(.222,.017,.102)],.006,"steel")
        self.axial("Wooden carry handle", .175,.257,.0115,"wood",.0125,z=.099,y=.018)
        self.box("Olive ammunition box",(.052,.006,-.151),(.186,.121,.146),"olive",.011)
        self.box("Ammo box lid",(.052,.006,-.081),(.194,.127,.017),"olive",.003)
        for y in (-.054,.066):
            self.box("Stamped ammo box rib",(.049,y,-.144),(.138,.004,.009),"olive",.002)
            self.box("Stamped ammo box rib",(.049,y,-.177),(.138,.004,.009),"olive",.002)
        for i in range(5):
            y=.045+i*.0039
            z=-.072+i*.015
            self.axial("Decorative exposed brass", .010,.056,.0063,"brass",z=z,y=y)
            self.axial("Decorative belt tip", .056,.072,.0063,"copper",.0024,z=z,y=y)
            self.axial("Dark belt link", .018,.041,.0079,"dark",z=z,y=y)
        self.axial("Bipod collar",.388,.411,.016,"edge")
        for sign in (-1,1):
            y=sign*.023
            self.profile("Folded bipod leg",[(.395,-.031),(.416,-.030),(.563,-.037),(.570,-.052),(.552,-.057),(.408,-.047)],.009,"steel",y)
        for sign in (-1,1):
            self.box("Side cover rail", (-.048,sign*.034,-.010),(.182,.004,.009),"edge")
            for x in (-.142,-.082,.084,.123):
                self.mark(x,sign*.033,.016,.004)

    def svd(self):
        self.long_stock("laminate")
        self.loft("Amber cheek rest",[(-.362,.014,.019,.032),(-.346,.019,.020,.043),(-.263,.019,.020,.044),(-.246,.014,.019,.033)],"laminate",.004)
        self.loft("Low receiver", [(-.165,.018,-.049,.028),(-.140,.024,-.056,.034),(.110,.023,-.049,.031),(.154,.018,-.032,.015)],"steel",.003)
        self.profile("Integral grip",[(-.130,-.018),(-.092,-.046),(-.112,-.091),(-.146,-.088),(-.178,-.059)],.033,"laminate",rim=.004)
        self.guard(-.061,-.042)
        self.profile("Compact magazine",[(.008,-.040),(.080,-.040),(.088,-.124),(.017,-.132)],.037,"steel",rim=.004)
        for y in (-.020,.020):
            for x in (.028,.048,.068):
                self.box("Short magazine stamping",(x,y,-.084),(.004,.002,.061),"edge", .001)
        self.loft("Vented wooden fore-end", [(.113,.020,-.043,.025),(.143,.023,-.048,.028),(.322,.018,-.032,.023),(.365,.014,-.024,.021)],"laminate",.0035)
        for side in (-1,1):
            for i in range(4):
                x=.157+i*.044
                self.tube("Recessed fore-end detail",(x,side*(.022-i*.00115),.003),(x+.024,side*(.022-i*.00115),.003),.0031,"dark")
        self.axial("Long slender barrel",.343,.685,.0095,"steel",.0065)
        self.axial("Short gas-block silhouette", .348,.437,.011,"edge",.008,z=.020)
        self.axial("Long muzzle silhouette",.655,.728,.011,"steel",.009)
        self.front_sight(.645,.051)
        self.box("Low optic bracket",(-.012,.006,.048),(.171,.028,.025),"steel")
        for x in (-.090,.038):
            self.box("Optic saddle",(x,.006,.069),(.023,.028,.028),"edge")
        self.axial("Scope main body",-.189,.115,.015,"steel",z=.082,y=.006)
        self.axial("Rubber eyecup",-.226,-.183,.021,"rubber",.015,z=.082,y=.006)
        self.axial("Objective shell",.080,.137,.016,"steel",.022,z=.082,y=.006)
        self.axial("Objective glass",.137,.138,.0165,"lens",z=.082,y=.006)
        self.tube("Adjustment cap",(-.021,.006,.087),(-.021,.006,.111),.012,"edge")

    def rocket(self, start, axis, size=1):
        def point(t):
            return tuple(a+b*t*size for a,b in zip(start, axis))
        silhouette=((0,.018),(.093,.019),(.150,.033),(.225,.033),(.287,.014),(.314,.006))
        for (a,ra),(b,rb) in zip(silhouette,silhouette[1:]):
            self.tube("Inert rocket profile",point(a),point(b),ra*size,"olive",rb*size,sides=24)
        self.tube("Muted stripe",point(.178),point(.183),.0335*size,"brass",sides=24)
        self.tube("Nose cap",point(.313),point(.323),.0062*size,"edge",.0052*size)

    def rpg(self):
        self.axial("External launch tube",-.395,.382,.025,"steel",.023)
        self.axial("Dark rear flare",-.584,-.390,.051,"steel",.026)
        self.axial("Flare rim",-.592,-.576,.054,"edge",.053)
        self.axial("Dark back face",-.593,-.591,.045,"dark")
        self.axial("Rear wood collar",-.398,-.341,.030,"shield",.034)
        self.axial("Wood heat shield",-.344,-.014,.034,"shield",.041)
        self.axial("Tapered wood end",-.018,.008,.041,"shield",.028)
        for x,radius in ((-.365,.034),(-.221,.038),(-.017,.043),(.329,.028)):
            self.axial("Exterior ferrule",x-.007,x+.007,radius,"edge")
        for x,z in ((.055,-.023),(.208,-.021)):
            self.box("Grip mount",(x,0,z),(.053,.040,.029),"steel")
            self.grip(x,z-.009,"wood")
        self.guard(.239,-.034)
        self.front_sight(.318,.057)
        self.profile("Rear sight silhouette",[(.060,.021),(.069,.070),(.091,.067),(.103,.026)],.021,"steel")
        self.rocket((.351,0,0),(1,0,0))

    def pack(self):
        # Pack origin is its attachment to the torso. Back is -X.
        self.box("Canvas back panel",(-.032,0,-.021),(.109,.273,.401),"canvas",.026)
        for i,y in enumerate((-.087,0,.087)):
            x=-.075
            tip_height=(.32,.39,.34)[i]
            self.box("Individual canvas sleeve",(x,y,-.039),(.112,.089,.379),"canvas",.022)
            self.tube("Rolled sleeve lip",(x,y-.040,.151),(x,y+.040,.151),.013,"seams")
            self.box("Visible pocket flap",(x-.059,y,.057),(.014,.079,.152),"seams",.012)
            self.box("Pocket webbing",(x-.071,y,-.015),(.011,.025,.200),"strap",.006)
            self.box("Metal buckle",(x-.080,y,.037),(.008,.033,.022),"edge",.003)
            self.line("Pocket seam",[(x-.056,y+.035,-.187),(x-.060,y+.035,-.134),(x-.061,y+.035,.011)],.0022,"seams")
            self.rocket((x+.016,y,tip_height-.323),(-.11,(i-1)*.035,.993))
        self.box("Lower horizontal webbing",(-.139,0,-.167),(.015,.260,.031),"strap",.008)
        for sign in (-1,1):
            y=sign*.100
            self.line("Shoulder webbing", [(-.028,y,.160),(.040,y,.193),(.126,y,.173),(.214,y,.114),(.236,y,-.028),(.197,y,-.130),(.042,y,-.167)],.013,"strap")


def wood_uv(objects, palette):
    woods = {palette[name] for name in ("wood", "laminate", "shield")}
    bpy.context.view_layer.update()
    for obj in objects:
        if obj.data.materials[0] not in woods:
            continue
        uv = obj.data.uv_layers.active or obj.data.uv_layers.new(name="Grain UV")
        for loop in obj.data.loops:
            p = obj.matrix_world @ obj.data.vertices[loop.vertex_index].co
            uv.data[loop.index].uv = (.51+p.x*.92, .48+2.3*(p.z+.29*p.y))
