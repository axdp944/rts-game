"""Build a standalone, reference-guided Apache art study; no Unreal changes.

Run with a Python environment containing bpy. Source coordinates: metres, +X nose,
+Z up. Exports a GLB with named rotor pivots and a complete editable Blender scene.
The studio objects are excluded from the GLB. Use --turntable for review frames.
"""

import argparse
import json
import math
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SourceAssets/Riverfront/Apache"
REVIEW = ROOT / "ReferenceArchive/Riverfront/Apache/landing-gear-review-05"
PARTS = []


def material(name, color, metal=0.0, rough=0.5, weather=False):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1)
    m.use_nodes = True
    nodes = m.node_tree.nodes
    bsdf = nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    if weather:
        tex = nodes.new("ShaderNodeTexNoise")
        tex.inputs["Scale"].default_value = 42
        tex.inputs["Detail"].default_value = 2
        ramp = nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.15
        ramp.color_ramp.elements[0].color = (*[v * .67 for v in color], 1)
        ramp.color_ramp.elements[1].position = .85
        ramp.color_ramp.elements[1].color = (*[v * 1.23 for v in color], 1)
        m.node_tree.links.new(tex.outputs["Fac"], ramp.inputs[0])
        m.node_tree.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = .065
        bump.inputs["Distance"].default_value = .006
        m.node_tree.links.new(tex.outputs["Fac"], bump.inputs["Height"])
        m.node_tree.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def finish(obj, mat, bevel=0, smooth=False, part=True):
    obj.data.materials.append(mat)
    if bevel:
        mod = obj.modifiers.new("Manufactured edge radii", "BEVEL")
        mod.width, mod.segments = bevel, 2
        mod = obj.modifiers.new("Weighted corner normals", "WEIGHTED_NORMAL")
    if smooth:
        for p in obj.data.polygons:
            p.use_smooth = True
    if part:
        PARTS.append(obj)
    return obj


def mesh(name, vertices, faces, mat, bevel=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    # Recalculate winding so both studio and exported backface culling agree.
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.select_set(False)
    return finish(obj, mat, bevel)


def box(name, loc, scale, mat, bevel=.025):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    obj = bpy.context.object
    obj.name, obj.dimensions = name, scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.select_set(False)
    return finish(obj, mat, bevel)


def uv(name, loc, scale, mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=12, radius=1, location=loc)
    obj = bpy.context.object
    obj.name, obj.scale = name, scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.select_set(False)
    return finish(obj, mat, smooth=True)


def cylinder(name, a, b, radius, mat, r2=None, sides=20):
    delta = Vector(b) - Vector(a)
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius,
                                  radius2=radius if r2 is None else r2,
                                  depth=delta.length, location=(Vector(a) + Vector(b)) / 2)
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = delta.to_track_quat("Z", "Y").to_euler()
    obj.select_set(False)
    return finish(obj, mat, bevel=.008 if radius > .05 else 0, smooth=True)


def line(name, points, radius, mat):
    for i, (a, b) in enumerate(zip(points, points[1:])):
        cylinder(f"{name}.{i}", a, b, radius, mat, sides=8)


def plate(name, pts, thickness, mat, bevel=.012):
    n = len(pts)
    verts = pts + [(x, y, z-thickness) for x, y, z in pts]
    faces = [tuple(range(n)), tuple(range(n, 2*n))]
    faces += [(i, (i+1) % n, (i+1) % n+n, i+n) for i in range(n)]
    return mesh(name, verts, faces, mat, bevel)


def loft(name, sections, mat, bevel=.02):
    """X, half width, bottom, top; chamfered octagonal fuselage sections."""
    verts = []
    for x, w, bottom, top in sections:
        h = top-bottom
        verts.extend([(x, y, z) for y, z in [
            (-w*.68, bottom), (w*.68, bottom), (w, bottom+h*.24),
            (w, top-h*.24), (w*.68, top), (-w*.68, top),
            (-w, top-h*.24), (-w, bottom+h*.24)]])
    faces = [tuple(range(7, -1, -1))]
    for i in range(len(sections)-1):
        faces += [(i*8+j, i*8+(j+1)%8, (i+1)*8+(j+1)%8, (i+1)*8+j) for j in range(8)]
    faces.append(tuple(range(len(verts)-8, len(verts))))
    return mesh(name, verts, faces, mat, bevel)


def nacelle(name, y, mat):
    sections=[(-2.60,.44,.43),(-2.38,.58,.53),(-1.15,.61,.56),
              (-.47,.60,.55),(-.28,.55,.51)]
    vertices=[]
    sides=24
    for x,w,h in sections:
        radius=.21
        for sy,sz,start in ((1,1,0),(-1,1,90),(-1,-1,180),(1,-1,270)):
            for i in range(6):
                a=math.radians(start+i*90/5)
                vertices.append((x,y+sy*(w-radius)+radius*math.cos(a),
                                 3.18+sz*(h-radius)+radius*math.sin(a)))
    faces=[tuple(range(sides-1,-1,-1))]
    faces += [(j*sides+i,j*sides+(i+1)%sides,(j+1)*sides+(i+1)%sides,(j+1)*sides+i)
              for j in range(len(sections)-1) for i in range(sides)]
    # Rounded rectangular shoulder rolls forward into the smaller circular inlet.
    front_start=(len(sections)-1)*sides
    inlet_start=len(vertices)
    for _,yy,zz in vertices[front_start:front_start+sides]:
        a=math.atan2(zz-3.20,yy-y)
        vertices.append((-.14,y+.295*math.cos(a),3.20+.295*math.sin(a)))
    faces += [(front_start+i,front_start+(i+1)%sides,inlet_start+(i+1)%sides,inlet_start+i)
              for i in range(sides)]
    obj=mesh(name,vertices,faces,mat)
    for polygon in obj.data.polygons:
        if len(polygon.vertices)==4:
            polygon.use_smooth=True
    return obj


def avionics_fairing(name,side,mat):
    # Broad shoulders beneath the narrow cockpit, tapering into the optical nose.
    sections=[(.25,.70,1.10,1.40,2.60),(.85,.70,1.25,1.40,2.57),
              (2.35,.62,1.22,1.44,2.40),(3.45,.49,.98,1.58,2.23),
              (4.08,.38,.70,1.76,2.10),(4.32,.35,.48,1.86,2.04)]
    vertices=[]
    for x,inner,outer,bottom,top in sections:
        vertices.extend((x,side*y,z) for y,z in ((inner,bottom+.04),(outer-.08,bottom),
            (outer,bottom+.08),(outer,top-.22),(outer-.12,top-.08),(inner,top)))
    faces=[tuple(range(5,-1,-1))]
    faces += [(j*6+i,j*6+(i+1)%6,(j+1)*6+(i+1)%6,(j+1)*6+i)
              for j in range(len(sections)-1) for i in range(6)]
    faces.append(tuple(range((len(sections)-1)*6,len(sections)*6)))
    return mesh(name,vertices,faces,mat,.025)


def side_panel(name,points,side,mat):
    vertices=points+[(x,y-side*.012,z) for x,y,z in points]
    return mesh(name,vertices,[(0,1,2,3),(7,6,5,4),(0,4,5,1),(1,5,6,2),
                              (2,6,7,3),(3,7,4,0)],mat,.006)


def intake_lip(name,y,mat,dark):
    profile=[(-.245,.285),(-.14,.305),(-.055,.29),(-.025,.255),
             (-.05,.222),(-.16,.21),(-.245,.205)]
    sides=40
    vertices=[(x,y+r*math.cos(i*math.tau/sides),3.20+r*math.sin(i*math.tau/sides))
              for x,r in profile for i in range(sides)]
    faces=[(j*sides+i,j*sides+(i+1)%sides,(j+1)*sides+(i+1)%sides,(j+1)*sides+i)
           for j in range(len(profile)-1) for i in range(sides)]
    obj=mesh(name,vertices,faces,mat)
    obj.data.materials.append(dark)
    for i,p in enumerate(obj.data.polygons):
        p.use_smooth=True
        p.material_index=1 if i>=4*sides else 0
    return obj


def pivot(name, loc, children):
    obj = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(obj)
    obj.location = loc
    bpy.context.view_layer.update()
    for child in children:
        child.parent = obj
        child.matrix_parent_inverse = obj.matrix_world.inverted()
    PARTS.append(obj)
    return obj


def cockpit(olive,edge,dark,steel,silver):
    """Open tandem cabin with two planar side panes per side and visible crew."""
    glass=material("Cockpit clear blue grey glazing",(.17,.26,.29),0,.09)
    glass.diffuse_color=(.17,.26,.29,.16)
    glass.surface_render_method="BLENDED"
    bs=glass.node_tree.nodes.get("Principled BSDF")
    bs.inputs["Alpha"].default_value=.16
    bs.inputs["IOR"].default_value=1.46
    # Thin alpha glazing exports consistently to GLB and keeps the interior clear.
    def side_y(x,z):
        return .72-.055*x-.15*(z-2.5)
    def prism(name,points,shift,mat):
        count=len(points)
        vertices=points+[tuple(a+b for a,b in zip(p,shift)) for p in points]
        faces=[tuple(range(count)),tuple(range(2*count-1,count-1,-1))]
        faces += [(i,(i+1)%count,(i+1)%count+count,i+count) for i in range(count)]
        return mesh(name,vertices,faces,mat)
    def pane(name,points):
        n=(Vector(points[1])-Vector(points[0])).cross(Vector(points[2])-Vector(points[0])).normalized()
        obj=prism(name,points,tuple(-.006*v for v in n),glass)
        obj["cockpit_glazing"]=True
        return obj
    def framed(name,points):
        pane(name,points)
        line("Canopy armor frame",points+points[:1],.026,edge)
    roof=[(.25,3.80),(1.10,3.84),(2.20,3.468),(3.50,2.95),(3.94,2.46)]
    def upper_z(x):
        a,b=(roof[1],roof[2]) if x<=2.20 else (roof[2],roof[3])
        return a[1]+(b[1]-a[1])*(x-a[0])/(b[0]-a[0])
    rear=[(.36,3.78),(1.10,3.82),(1.65,upper_z(1.65)),(1.65,2.86),(.76,2.90)]
    front=[(1.77,upper_z(1.77)),(2.20,3.468),(3.47,upper_z(3.47)),
           (3.83,2.46),(3.73,2.38),(3.05,2.40),(1.77,2.76)]
    for side in (-1,1):
        def points(outline):
            return [(x,side*side_y(x,z),z) for x,z in outline]
        framed(f"Cockpit side glazing {side} rear",points(rear))
        framed(f"Cockpit side glazing {side} front",points(front))
        for name,outline in (
            ("Cockpit rear side closure",[(.25,3.80),(.36,3.78),(.76,2.90),(.25,2.42)]),
            ("Cockpit center pillar",[(1.65,upper_z(1.65)),(1.77,upper_z(1.77)),(1.77,2.76),(1.65,2.86)]),
            ("Cockpit lower sill",[(.25,2.42),(3.94,2.26),(3.83,2.46),(3.73,2.38),(3.05,2.40),
                                    (1.77,2.76),(1.65,2.86),(.76,2.90)]),
            ("Cockpit nose surround",[(3.47,2.96),(3.50,2.95),(3.94,2.46),(3.94,2.26),(3.83,2.46)])):
            prism(name,points(outline),(0,-side*.025,0),olive)
        line("Cockpit sill bead",points([(.76,2.90),(1.65,2.86),(1.77,2.76),(3.05,2.40),
                                        (3.73,2.38),(3.83,2.46)]),.029,edge)
        for x,z in ((1.27,2.57),(2.55,2.43)):
            yy=side_y(x,z)
            line("Door grab handle",[(x,side*(yy+.035),z),(x+.20,side*(yy+.035),z)],.014,steel)
        for outline in (rear,front):
            for a,b in zip(outline,outline[1:]+outline[:1]):
                length=math.dist(a,b)
                for j in range(1,max(2,int(length/.17))):
                    t=j/max(2,int(length/.17))
                    x=a[0]+(b[0]-a[0])*t
                    z=a[1]+(b[1]-a[1])*t
                    uv("Canopy fastener",(x,side*(side_y(x,z)+.023),z),(.007,.005,.007),silver)
    # Every front pane uses the exact same end vertices as its bordering frame.
    for i,((x,z),(xx,zz)) in enumerate(zip(roof,roof[1:])):
        pts=[(x,-side_y(x,z),z),(x,side_y(x,z),z),
             (xx,side_y(xx,zz),zz),(xx,-side_y(xx,zz),zz)]
        obj=pane(f"Cockpit forward glazing {i}",pts)
        obj["frame_edge_gap_m"]=0.0
        line("Canopy roof frame",pts+pts[:1],.025,edge)
    for side in (-1,1):
        line("Canopy roof longeron",[(x,side*side_y(x,z),z) for x,z in roof],.029,edge)
    # Physical back wall and floors; there is no opaque solid behind the panes.
    back=[(.25,-.65,2.42),(.25,.65,2.42),(.25,side_y(.25,3.8),3.80),(.25,-side_y(.25,3.8),3.80)]
    prism("Cockpit rear bulkhead",back,(-.04,0,0),olive)
    nose=[(3.94,-side_y(3.94,2.46),2.46),(3.94,side_y(3.94,2.46),2.46),
          (4.26,.37,2.30),(4.26,-.37,2.30)]
    prism("Cockpit forward coaming",nose,(0,0,-.035),olive)
    box("Cabin rear floor",(.96,0,2.36),(.70,.98,.06),dark,.015)
    box("Cabin front floor",(2.65,0,2.02),(.95,.83,.06),dark,.015)
    line("Windscreen wiper",[(3.88,-.21,2.53),(3.72,-.15,2.73),(3.56,.23,2.90)],.011,steel)

    # Reuse the approved textured US infantry body and face meshes in seated poses.
    import sys
    from apache_flight_crew import build_flight_crew
    build_flight_crew(sys.modules[__name__],olive,dark,steel)
    screen=material("Cabin subdued instrument screens",(.012,.065,.072),.1,.35)
    node=screen.node_tree.nodes.get("Principled BSDF")
    node.inputs["Emission Color"].default_value=(.012,.065,.072,1)
    node.inputs["Emission Strength"].default_value=.65
    # Deep avionics pedestal occupies the space between the two seats.
    box("Cabin rear instrument pedestal",(1.89,0,2.79),(.80,.61,.76),dark,.035)
    box("Cabin rear instrument hood",(1.82,0,3.20),(.88,.68,.08),dark,.025)
    for zz in (2.79,3.06):
        for side in (-1,1):
            box("Cabin rear display bezel",(1.475,side*.15,zz),(.035,.266,.227),steel,.012)
            box("Cabin rear display",(1.453,side*.15,zz),(.008,.225,.179),screen,.007)
            for j in range(3):
                uv("Cabin rear control knob",(1.443,side*(.075+.07*j),zz-.105),(.009,.009,.009),silver)
    box("Cabin front instrument panel",(3.25,0,2.64),(.30,.56,.36),dark,.025)
    box("Cabin front instrument hood",(3.22,0,2.84),(.42,.62,.065),dark,.022)
    for side in (-1,1):
        box("Cabin front display",(3.092,side*.145,2.67),(.008,.225,.17),screen,.008)
        for j in range(3):
            uv("Cabin front control knob",(3.084,side*(.075+.07*j),2.525),(.009,.009,.009),silver)


def build():
    PARTS.clear()
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    olive = material("CARC olive drab", (.058, .073, .046), .23, .64, True)
    panel = material("Service panels", (.073, .087, .055), .23, .58, True)
    edge = material("Painted frame edges", (.17, .181, .124), .28, .49)
    dark = material("Recesses and grille voids", (.014, .020, .017), .15, .77)
    rubber = material("Tire rubber", (.021, .025, .023), .0, .9)
    steel = material("Rotor and gun steel", (.095, .113, .107), .7, .36)
    silver = material("Hydraulic piston", (.39, .43, .42), .85, .24)
    blade = material("Composite rotor blades", (.028, .035, .032), .3, .47)
    lens = material("Sensor optical coating", (.045, .12, .15), .65, .13)
    cream = material("Low visibility stencils", (.43, .44, .30), .05, .73)
    red = material("Port navigation red", (.36, .015, .009), .1, .28)
    green = material("Starboard navigation green", (.015, .32, .12), .1, .28)

    loft("Armored forward fuselage", [(-3.5,.47,1.75,2.75), (-2.6,.73,1.42,3.06),
         (-.5,.85,1.37,3.17), (.22,.84,1.38,2.56), (1.1,.82,1.40,2.50),
         (2.2,.73,1.45,2.28), (2.9,.67,1.48,2.25), (4.15,.49,1.66,2.26), (4.57,.34,1.83,2.28)], olive)
    loft("Transmission spine", [(-2.4,.49,2.72,3.41), (-1.0,.60,2.70,3.62),
         (.25,.58,2.78,3.69), (.65,.49,2.8,3.48)], olive)
    cockpit(olive,edge,dark,steel,silver)

    # Pronounced flared avionics bays and their broad upper fairings.
    for s in (-1, 1):
        avionics_fairing(f"Avionics cheek {s}",s,olive)
        for x1,x2,y1,y2,z1,z2 in ((1.00,2.22,1.254,1.230,2.24,2.08),
                                  (2.48,3.30,1.200,1.021,2.10,1.98)):
            pts=[(x1,s*y1,1.59 if x1<2 else 1.69),(x2,s*y2,1.64 if x1<2 else 1.76),
                 (x2,s*y2,z2),(x1,s*y1,z1)]
            side_panel("Cheek removable panel",pts,s,panel)
            line("Cheek panel seam",pts+pts[:1],.007,dark)
            for x,y,z in pts:
                uv("Cheek panel screw",(x+.025 if x==x1 else x-.025,y+s*.014,z+.025 if z<1.8 else z-.025),
                   (.012,.007,.012),edge)

    # Twin nacelles, intake lips, deep dark inlet and exhaust with louver detail.
    for s in (-1, 1):
        y = s*1.15
        nacelle(f"Turboshaft nacelle {s}",y,olive)
        intake_lip("Intake rolled lip",y,olive,dark)
        cylinder("Intake shadow",(-.254,y,3.20),(-.246,y,3.20),.205,dark,sides=40)
        uv("Intake center fairing",(-.225,y,3.20),(.045,.052,.052),steel)
        for j in range(6):
            a = j*math.tau/6
            cylinder("Intake vane",(-.234,y+.09*math.cos(a),3.20+.09*math.sin(a)),
                     (-.234,y+.19*math.cos(a),3.20+.19*math.sin(a)),.007,steel,sides=6)
        box("Exhaust shroud",(-2.62,y,3.15),(.30,1.00,.65),olive,.09)
        box("Exhaust outlet",(-2.779,y,3.17),(.025,.81,.45),dark,.035)
        for j in range(5):
            box("Exhaust thermal louver",(-2.802,y,3.015+j*.075),(.06,.77,.018),steel,.004)
        for x in (-2.15,-1.35,-.60):
            line("Nacelle panel joint",[(x,y+s*.57,2.84),(x,y+s*.614,3.18),(x,y+s*.56,3.61)],.008,dark)
        for x in (-2.02,-1.29):
            box("Engine access latch",(x,y+s*.615,3.22),(.13,.025,.055),steel,.009)
        # Wing roots, swept stub wings and two suspension stations on each side.
        pts=[(.20,s*.70,2.23),(-1.42,s*.70,2.23),(-1.92,s*2.66,2.07),(-.82,s*2.78,2.07)]
        plate(f"Stub wing {s}", pts,.13,olive,.035)
        line("Wing leading edge",[pts[0],pts[3]],.028,edge)
        for yy in (1.63,2.34):
            box("Stores suspension pylon",(-.91,s*yy,1.82),(.62,.14,.48),olive,.035)
        # Nineteen openings: one center, six around it, twelve in the outer ring.
        py = s*1.63
        cylinder("Nineteen tube rocket pod",(-1.95,py,1.56),(.12,py,1.56),.30,olive,sides=36)
        cylinder("Rocket pod front ring",(.12,py,1.56),(.18,py,1.56),.307,steel,sides=36)
        cylinder("Rocket pod dark face",(.18,py,1.56),(.185,py,1.56),.275,dark,sides=36)
        holes=[(0,0)]+[(r*math.cos(i*math.tau/n),r*math.sin(i*math.tau/n)) for r,n in ((.102,6),(.205,12)) for i in range(n)]
        for dy,dz in holes:
            cylinder("Rocket tube lip",(.187,py+dy,1.56+dz),(.205,py+dy,1.56+dz),.046,steel,sides=10)
            cylinder("Rocket tube bore",(.206,py+dy,1.56+dz),(.208,py+dy,1.56+dz),.034,dark,sides=10)
        # Two rail tiers and four stylized Hellfire stores per outer station.
        for zz in (1.34,1.70):
            box("Missile rack cross member",(-1.04,s*2.35,zz),(.23,.79,.09),steel,.015)
            for offset in (-.23,.23):
                yy=s*2.35+offset
                box("Missile launch rail",(-.97,yy,zz+.08),(1.51,.085,.065),steel,.012)
                cylinder("Guided missile body",(-2.02,yy,zz),(.12,yy,zz),.087,olive,sides=16)
                cylinder("Missile ogive",(.12,yy,zz),(.44,yy,zz),.087,blade,r2=.016,sides=16)
                cylinder("Missile band",(-.24,yy,zz),(-.19,yy,zz),.090,cream,sides=16)
                for a in (0,math.pi/2,math.pi,3*math.pi/2):
                    dy,dz=math.cos(a),math.sin(a)
                    mesh("Missile stabilizer",[(-1.92,yy+.07*dy,zz+.07*dz),(-1.47,yy+.07*dy,zz+.07*dz),
                         (-1.80,yy+.22*dy,zz+.22*dz),(-1.99,yy+.22*dy,zz+.22*dz)],[(0,1,2,3)],olive)
        uv("Wing navigation light",(-.82,s*2.78,2.05),(.09,.055,.052),red if s<0 else green)

    # Tail boom tapers and rises into the vertical stabilizer.
    loft("Tapered tail boom", [(-2.5,.59,1.69,2.75),(-3.6,.49,1.89,2.77),
         (-5.2,.34,2.13,2.79),(-7.0,.23,2.38,2.88),(-8.42,.19,2.54,2.97)],olive)
    for x,w,z in [(-4.1,.43,2.37),(-5.7,.31,2.48),(-7.4,.22,2.67)]:
        for s in (-1,1):
            line("Tail service joint",[(x,s*w,z-.20),(x,s*(w+.015),z+.21)],.009,dark)
    mesh("Swept vertical tail",[(-8.44,-.13,2.57),(-7.80,-.13,2.77),(-8.29,-.13,5.04),(-9.05,-.13,5.18),
         (-8.44,.13,2.57),(-7.80,.13,2.77),(-8.29,.13,5.04),(-9.05,.13,5.18)],
         [(0,1,2,3),(4,7,6,5),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)],olive,.025)
    plate("Horizontal stabilator",[(-7.55,-2.0,2.52),(-8.35,-1.99,2.49),(-8.42,1.99,2.49),
         (-7.55,2.0,2.52),(-7.15,.28,2.63),(-7.15,-.28,2.63)],.07,olive)
    line("Tail antenna",[(-8.63,0,5.11),(-8.78,0,6.08)],.012,steel)
    # Unequal angular spacing gives the characteristic scissor tail rotor.
    cylinder("Tail rotor gearbox",(-8.57,-.13,4.35),(-8.57,-.47,4.35),.19,olive)
    start=len(PARTS)
    center=Vector((-8.57,-.53,4.35))
    for deg in (15,70,195,250):
        a=math.radians(deg)
        u=Vector((math.cos(a),0,math.sin(a)))
        v=Vector((-math.sin(a),0,math.cos(a)))
        pts=[tuple(center+u*r+v*w) for r,w in ((.12,-.055),(.98,-.07),(1.10,.10),(.35,.14))]
        mesh("Scissor tail rotor blade",pts,[(0,1,2,3)],blade,.005)
    cylinder("Tail rotor hub",(-8.57,-.64,4.35),(-8.57,-.43,4.35),.115,steel)
    tail=pivot("TailRotor_PIVOT",center,PARTS[start:])

    # Fixed gear: forward cross-tube pivots, rearward trailing arms and inboard oleos.
    def wheel(name, x,y,z,r,w):
        cylinder(name+" tire",(x,y-w/2,z),(x,y+w/2,z),r,rubber,sides=32)
        for side in (-1,1):
            yy=y+side*(w/2+.006)
            cylinder(name+" wheel rim",(x,yy,z),(x,yy+side*.015,z),r*.57,olive,sides=24)
            cylinder(name+" axle cap",(x,yy+side*.016,z),(x,yy+side*.026,z),r*.23,steel,sides=16)
        for i in range(28):
            a=i*math.tau/28
            p=box(name+" tread",(x+r*math.sin(a),y,z+r*math.cos(a)),(.060,w*.88,.018),rubber,.005)
            p.rotation_euler.y=a
    for s in (-1,1):
        # +X points toward the nose, so the wheel must lie at a smaller X than its mount.
        forward=Vector((2.24,s*.76,1.63))
        axle=Vector((.65,s*1.48,.46))
        lower=forward.lerp(axle,.80)
        upper=Vector((1.45,s*.80,1.78))
        collar=upper.lerp(lower,.70)
        cylinder(f"Main gear forward pivot {s}",(forward.x,s*.65,forward.z),
                 (forward.x,s*.94,forward.z),.135,olive)
        cylinder(f"Main gear trailing arm {s}",forward,axle,.082,olive)
        cylinder(f"Main gear upper shock {s}",upper,collar,.097,olive)
        cylinder(f"Main gear shock gland {s}",upper.lerp(lower,.66),upper.lerp(lower,.73),.103,steel)
        cylinder(f"Main gear chrome piston {s}",collar,lower,.052,silver)
        for name,point in (("upper",upper),("lower",lower)):
            cylinder(f"Main gear {name} shock clevis {s}",point+Vector((0,-.095,0)),
                     point+Vector((0,.095,0)),.087,steel)
            for d in (-1,1):
                uv(f"Main gear {name} pivot bolt {s}",point+Vector((0,d*.102,0)),(.036,.012,.036),silver)
        direction=(axle-forward).normalized()
        # Clamps and a routed brake line follow the arm, without obscuring its rake.
        for t in (.28,.49,.67):
            point=forward.lerp(axle,t)
            cylinder(f"Main gear arm clamp {s}",point-direction*.018,point+direction*.018,.090,steel)
        line(f"Main gear brake hose {s}",[tuple(forward+Vector((0,-s*.09,0))),
             tuple(lower+Vector((0,-s*.09,.015))),tuple(axle+Vector((0,-s*.09,.06)))],.012,dark)
        cylinder(f"Gear axle {s}",(.65,s*1.35,.46),(.65,s*1.68,.46),.073,steel)
        wheel(f"Main landing wheel {s}",.65,s*1.60,.46,.43,.24)
        line("Crew foot step",[(1.12,s*.79,1.53),(.94,s*1.08,1.28),(.40,s*1.08,1.28),(.31,s*.78,1.53)],.024,steel)
    cylinder("Tail gear leg",(-8.14,0,2.55),(-8.72,0,1.45),.050,steel)
    cylinder("Tail gear brace",(-7.80,0,2.44),(-8.62,0,1.69),.027,steel)
    wheel("Tail caster",-8.74,0,1.35,.21,.14)

    # Nose-mounted optical heads and a single-barrel chain gun under the chin.
    box("Sensor supporting yoke",(4.48,0,2.08),(.48,.97,.42),olive,.10)
    uv("TADS optical head",(4.73,-.24,2.02),(.37,.34,.32),olive)
    cylinder("Large TADS optical surround",(4.93,-.24,2.04),(5.06,-.24,2.04),.236,blade)
    cylinder("Large TADS objective",(5.062,-.24,2.04),(5.075,-.24,2.04),.186,lens)
    box("TADS right sensor",(4.87,.31,2.06),(.29,.37,.44),olive,.075)
    cylinder("Right objective",(5.02,.31,2.08),(5.04,.31,2.08),.124,lens)
    uv("Upper pilot night sensor",(4.46,0,2.43),(.25,.29,.20),olive)
    cylinder("PNVS window",(4.65,0,2.43),(4.69,0,2.43),.125,lens)
    gun_start=len(PARTS)
    cylinder("Gun azimuth bearing",(3.12,0,1.42),(3.12,0,1.17),.23,steel)
    box("Chain gun receiver",(3.33,0,1.06),(.65,.27,.24),steel,.035)
    cylinder("Single chain gun barrel",(3.55,0,1.08),(4.85,0,1.02),.039,steel,sides=16)
    cylinder("Gun muzzle collar",(4.75,0,1.025),(4.95,0,1.016),.054,steel,sides=16)
    cylinder("Gun muzzle bore",(4.951,0,1.016),(4.957,0,1.016),.034,dark,sides=16)
    line("Chain gun cradle",[(2.87,-.22,1.32),(2.98,-.25,.89),(3.70,-.25,.89),(3.93,-.13,1.15)],.033,steel)
    line("Ammunition flexible chute",[(2.57,.27,1.46),(2.65,.38,1.06),(3.11,.30,.98)],.088,blade)
    pivot("ChinGun_PIVOT",(3.12,0,1.29),PARTS[gun_start:])

    # Mast, articulated hub, pushrods, and four long blades with swept tips.
    cylinder("Transmission deck",(-.40,0,3.42),(-.40,0,3.75),.45,olive)
    cylinder("Rotor mast",(-.40,0,3.69),(-.40,0,4.34),.11,steel)
    for z,r in ((3.93,.31),(4.02,.26),(4.26,.24)):
        cylinder("Swashplate",(-.40,0,z),(-.40,0,z+.055),r,steel,sides=32)
    rotor_start=len(PARTS)
    for i in range(4):
        a=i*math.pi/2+.27
        def rot(x,y,z):
            return (-.40+x*math.cos(a)-y*math.sin(a),x*math.sin(a)+y*math.cos(a),z)
        cylinder("Blade hub grip",rot(.05,0,4.28),rot(.76,0,4.28),.085,steel)
        box("Hub pitch bearing",rot(.54,0,4.28),(.24,.24,.17),steel,.025)
        cylinder("Pitch link",rot(.30,.13,3.97),rot(.70,.14,4.26),.019,silver)
        pts=[rot(x,y,z) for x,y,z in [(.68,-.11,4.31),(1.1,-.14,4.31),(6.60,-.20,4.22),
             (7.25,-.40,4.17),(7.28,-.10,4.18),(6.65,.23,4.24),(1.05,.23,4.34),(.68,.10,4.33)]]
        plate("Main composite rotor blade",pts,.035,blade,.009)
        line("Blade leading erosion strip",[rot(1.12,-.145,4.32),rot(6.60,-.20,4.23),rot(7.23,-.39,4.18)],.011,steel)
    main=pivot("MainRotor_PIVOT",(-.40,0,4.28),PARTS[rotor_start:])
    cylinder("Radar mast extension",(-.40,0,4.32),(-.40,0,4.89),.085,steel)
    cylinder("Radar pedestal",(-.40,0,4.72),(-.40,0,4.88),.22,olive)
    box("Longbow radar radome",(-.40,0,5.07),(1.65,1.20,.50),olive,.235)
    # Readable vents, access panels, fasteners and restrained identification.
    for s in (-1,1):
        for x in (-.18,-.83):
            box("Transmission ventilation grille",(x,s*.615,3.38),(.34,.026,.24),dark,.015)
            for j in range(5):
                box("Vent slat",(x-.13+j*.065,s*.636,3.38),(.017,.026,.22),steel,.003)
        for x in (-1.85,-.93,.02):
            box("Lower avionics access",(x,s*.842,1.93),(.48,.024,.41),panel,.025)
            for dx in (-.19,.19):
                for dz in (-.16,.16):
                    uv("Access screw",(x+dx,s*.86,1.93+dz),(.013,.010,.013),edge)
        for x in (1.1,2.0,2.9):
            line("Belly panel join",[(x,s*.55,1.48),(x,s*.78,1.69)],.009,dark)
        line("Upper engine grab rail",[(-2.18,s*1.27,3.72),(-2.09,s*1.29,3.92),(-1.50,s*1.29,3.92)],.021,steel)
        box("Countermeasure dispenser",(-3.08,s*.62,2.03),(.33,.27,.28),steel,.025)
        for j in range(4):
            for k in range(3):
                cylinder("Dispenser cell",(-3.27,s*(.55+j*.046),1.96+k*.065),(-3.28,s*(.55+j*.046),1.96+k*.065),.019,dark,sides=6)
        # Generic subdued text; no copied shark mouth or national markings.
        bpy.ops.object.text_add(location=(-5.96,s*.335,2.49))
        text=bpy.context.object
        text.name="Subdued tail serial"
        text.data.body="RF 064"
        text.data.size=.15
        text.data.extrude=.0005
        text.rotation_euler=(math.pi/2,0,0 if s<0 else math.pi)
        text.data.materials.append(cream)
        bpy.ops.object.convert(target="MESH")
        text.select_set(False)
        PARTS.append(text)
    line("Dorsal aerial",[(-3.45,0,2.79),(-3.58,0,3.54)],.015,steel)
    line("Belly blade aerial",[(-4.45,0,2.08),(-4.60,0,1.54)],.022,olive)
    # Root makes later scaling/import explicit while retaining separate pivots.
    roots=[obj for obj in PARTS if obj.parent is None]
    root=pivot("AH64_Apache_ART_ROOT",(0,0,0),roots)
    return root,main,tail


def aim(obj, point):
    obj.rotation_euler=(Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()


def studio():
    floor=material("Studio blue graphite",(.042,.061,.075),.1,.73)
    bpy.ops.mesh.primitive_plane_add(size=200)
    finish(bpy.context.object,floor,part=False)
    bpy.context.object.name="STUDIO ground"
    bpy.context.object.location.z=-.03
    world=bpy.data.worlds.new("Soft blue studio")
    bpy.context.scene.world=world
    world.use_nodes=True
    world.node_tree.nodes["Background"].inputs[0].default_value=(.13,.17,.22,1)
    world.node_tree.nodes["Background"].inputs[1].default_value=.45
    for name,loc,power,size,color in [
        ("Key softbox",(6,-7,12),2500,8,(1,.89,.73)),
        ("Cool fill",(2,8,8),2100,7,(.64,.79,1)),
        ("Rim softbox",(-8,-3,11),3200,6,(.79,.88,1)),
        ("Nose fill",(10,-1,5),700,5,(1,.96,.88))]:
        data=bpy.data.lights.new(name,"AREA")
        data.energy,data.shape,data.size,data.color=power,"DISK",size,color
        obj=bpy.data.objects.new(name,data)
        bpy.context.collection.objects.link(obj)
        obj.location=loc
        aim(obj,(-1,0,2))
    data=bpy.data.cameras.new("Review camera")
    camera=bpy.data.objects.new("Review camera",data)
    bpy.context.collection.objects.link(camera)
    camera.location=(14,-20,10)
    aim(camera,(-1.5,0,2.45))
    data.type="ORTHO"
    data.ortho_scale=21.0
    scene=bpy.context.scene
    scene.camera=camera
    scene.render.engine="CYCLES"
    scene.cycles.samples=24
    scene.cycles.use_denoising=True
    # Prefer an available GPU, with CPU fallback for machines without CUDA.
    prefs=bpy.context.preferences.addons["cycles"].preferences
    try:
        prefs.compute_device_type="OPTIX"
        prefs.get_devices()
        gpu=[d for d in prefs.devices if d.type=="OPTIX"]
        for d in prefs.devices:
            d.use=d in gpu
        if gpu:
            scene.cycles.device="GPU"
    except (TypeError,RuntimeError):
        pass
    scene.render.resolution_x=1500
    scene.render.resolution_y=1000
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"
    scene.view_settings.view_transform="AgX"
    scene.render.film_transparent=False
    return scene,camera


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--turntable",action="store_true")
    parser.add_argument("--fast-review",action="store_true",help="Use Eevee for the high-resolution stills as well")
    parser.add_argument("--frames",type=int,default=108)
    args=parser.parse_args()
    ASSETS.mkdir(parents=True,exist_ok=True)
    REVIEW.mkdir(parents=True,exist_ok=True)
    root,main_rotor,tail_rotor=build()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action="DESELECT")
    for obj in PARTS:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=root
    bpy.ops.export_scene.gltf(filepath=str(ASSETS/"AH64_Apache.glb"),use_selection=True,
        export_format="GLB",export_apply=True,export_animations=False,export_materials="EXPORT")
    scene,camera=studio()
    if args.fast_review:
        scene.render.engine="BLENDER_EEVEE"
        scene.eevee.taa_render_samples=96
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache.blend"))
    stats={"shell_revision":5,"objects":len(PARTS),"mesh_triangles":sum(sum(len(p.vertices)-2 for p in o.data.polygons) for o in PARTS if o.type=="MESH"),
        "coordinates":"metres, +X nose, +Z up; GLB exporter converts to glTF Y-up",
        "pivots":["AH64_Apache_ART_ROOT","MainRotor_PIVOT","TailRotor_PIVOT","ChinGun_PIVOT"],
        "status":"Standalone art study. No game import, gameplay or balance changes."}
    (ASSETS/"model-info.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(stats),flush=True)
    for name,loc,scale,target in [
        ("apache-hero",(14,-20,10),21.0,(-1.5,0,2.45)),
        ("apache-side",(2,-24,6.8),20.5,(-1.5,0,2.55)),
        ("apache-rear",(-18,15,10),21.0,(-1.5,0,2.45)),
        ("apache-detail",(12,-13,7.0),11.3,(1.1,0,2.6))]:
        camera.location=loc
        camera.data.ortho_scale=scale
        aim(camera,target)
        scene.render.filepath=str(REVIEW/f"{name}.png")
        bpy.ops.render.render(write_still=True)
        print(f"Rendered {name}",flush=True)
    if args.turntable:
        frames=ROOT/"Intermediate/ApacheGear05Frames"
        frames.mkdir(parents=True,exist_ok=True)
        scene.render.resolution_x=1152
        scene.render.resolution_y=768
        scene.render.engine="BLENDER_EEVEE"
        scene.eevee.taa_render_samples=24
        camera.data.ortho_scale=21.0
        for i in range(args.frames):
            a=-.95+i*math.tau/args.frames
            camera.location=(-1.5+24*math.cos(a),24*math.sin(a),10)
            aim(camera,(-1.5,0,2.5))
            # Slow inspection motion keeps the blade shape visible.
            main_rotor.rotation_euler.z=i*.075
            tail_rotor.rotation_euler.y=i*.14
            scene.render.filepath=str(frames/f"frame-{i:04d}.png")
            bpy.ops.render.render(write_still=True)
            if i%12==0:
                print(f"Turntable {i+1}/{args.frames}",flush=True)
    print("Apache art generation complete",flush=True)


if __name__=="__main__":
    main()
