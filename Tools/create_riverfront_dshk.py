"""Create a standalone DShK M1938 AA tripod and standard-infantry gunner/loader art scene.

Original external geometry guided by supplied photos. No functional internals or
gameplay implementation. The current standard textured infantry meshes and actual skinning rigs supply the crew.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import shutil
from functools import lru_cache

import bpy
from mathutils import Matrix,Quaternion,Vector

import create_riverfront_apache as art
import dshk_standard_crew as standard
from animate_riverfront_apache import aim,linear_keys
from animate_riverfront_apache_gun import emission,smooth
from animate_riverfront_apache_gun_ejection import alpha_material,case_position

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/DShK-M1938"
ARCHIVE=ROOT/"ReferenceArchive/Riverfront/DShK-M1938"
REVIEW=ARCHIVE/"review-02"
FRAMES=ROOT/"Intermediate/DShKReview02"
FIRING_SCENE=ASSETS/"DShK_M1938_Fire02.blend"
FPS=120
END=960
SHOTS=[2+i*.1 for i in range(12)]+[4+i*.1 for i in range(8)]
PARTS=art.PARTS
BOX=art.box
CYL=art.cylinder
UV=art.uv
LINE=art.line
MESH=art.mesh
PIVOT_Z=1.37
VISIBLE_BELT_PITCHES=24
LOADER_SUPPORTS=(.17,.41)


def empty(name,parent=None,loc=(0,0,0)):
    obj=bpy.data.objects.new(name,None)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent=parent
    obj.location=loc
    PARTS.append(obj)
    return obj


def keep(obj,parent):
    bpy.context.view_layer.update()
    world=obj.matrix_world.copy()
    obj.parent=parent
    obj.matrix_parent_inverse=Matrix.Identity(4)
    obj.matrix_world=world
    return obj


def ring(name,x,y,z,radius,thickness,mat):
    points=[(x,y+radius*math.cos(i*math.tau/96),z+radius*math.sin(i*math.tau/96)) for i in range(97)]
    # A single mesh tube keeps each circular sight ring inspectable in the export.
    vertices=[]
    for i in range(96):
        a=i*math.tau/96
        for j in range(6):
            b=j*math.tau/6
            vertices.append((x+thickness*math.sin(b),y+(radius+thickness*math.cos(b))*math.cos(a),
                             z+(radius+thickness*math.cos(b))*math.sin(a)))
    faces=[(i*6+j,i*6+(j+1)%6,((i+1)%96)*6+(j+1)%6,((i+1)%96)*6+j)
           for i in range(96) for j in range(6)]
    return MESH(name,vertices,faces,mat)


def primitive_parent(start,parent):
    for obj in PARTS[start:]:
        if obj!=parent and obj.parent is None:keep(obj,parent)


def elbow(shoulder,hand,bend):
    delta=hand-shoulder
    d=min(.495,max(.05,delta.length))
    axis=delta.normalized()
    side=bend-axis*bend.dot(axis)
    if side.length<.001:side=axis.cross(Vector((0,1,0)))
    along=(.255**2-.255**2+d*d)/(2*d)
    return shoulder+axis*along+side.normalized()*math.sqrt(max(0,.255**2-along**2))


def crew(role,hips,yaw,mats,root):
    return standard.create(art,role,hips,yaw,mats,root,empty)


def pose_arms(actor,hands,frame=None):
    bpy.context.view_layer.update()
    inverse=actor["torso"].matrix_world.inverted()
    errors=[]
    for (side,upper,fore),hand_world in zip(actor["arms"],hands):
        shoulder=Vector((.03,side*.215,.40))
        hand=inverse@Vector(hand_world)
        joint=elbow(shoulder,hand,Vector((-.1,side*.8,-.7)))
        upper.location=shoulder
        upper.rotation_quaternion=Vector((0,0,-1)).rotation_difference((joint-shoulder).normalized())
        fore.location=joint
        fore.rotation_quaternion=Vector((0,0,-1)).rotation_difference((hand-joint).normalized())
        errors.append(abs((hand-joint).length-.255))
        if frame is not None:
            for obj in (upper,fore):
                obj.keyframe_insert("location",frame=frame)
                obj.keyframe_insert("rotation_quaternion",frame=frame)
    standard.drive(actor,frame)
    return max(errors)


def belt_curve(u,end_shift=0):
    a=Vector((-.29,-.60,1.243-PIVOT_Z))
    b=Vector((-.31,-.61,1.72-PIVOT_Z))
    c=Vector((-.19,-.31,1.57-PIVOT_Z))
    d=Vector((-.20,-.067,1.57-PIVOT_Z))
    # Concentrate the recoil offset at the receiver. The supply can stays on
    # the cradle while the near end of the belt follows the moving cover.
    return (1-u)**3*a+3*(1-u)**2*u*b+3*(1-u)*u*u*c+u**3*d+Vector((end_shift*u**4,0,0))


@lru_cache(maxsize=1)
def curve_table():
    points=[belt_curve(i/200) for i in range(201)]
    lengths=[0.0]
    for a,b in zip(points,points[1:]):lengths.append(lengths[-1]+(b-a).length)
    return points,lengths


def belt_point(fraction,shift=0):
    _,lengths=curve_table()
    distance=max(0,min(1,fraction))*lengths[-1]
    for i in range(1,len(lengths)):
        if lengths[i]>=distance:
            u=(i-1+(distance-lengths[i-1])/max(.000001,lengths[i]-lengths[i-1]))/200
            return belt_curve(u,shift),u
    return belt_curve(1,shift),1


def cartridge_template(brass,copper,links):
    start=len(PARTS)
    CYL("Belt cartridge brass",(-.066,0,0),(.035,0,0),.009,brass,r2=.008,sides=16)
    CYL("Belt cartridge base",(-.070,0,0),(-.066,0,0),.0097,brass,sides=16)
    CYL("Belt projectile",(.035,0,0),(.071,0,0),.0067,copper,r2=.001,sides=16)
    CYL("Belt primer",(-.0705,0,0),(-.0701,0,0),.0028,copper,sides=12)
    for x in (-.035,.003):
        CYL("Belt steel loop",(x-.003,0,0),(x+.003,0,0),.0107,links,sides=12)
    BOX("Belt joining tab",(-.016,.012,0),(.028,.010,.004),links,.001)
    return PARTS[start:]


def instantiate(template,name,parent):
    group=empty(name,parent)
    for source in template:
        obj=bpy.data.objects.new(name+" "+source.name,source.data)
        bpy.context.scene.collection.objects.link(obj)
        obj.matrix_basis=source.matrix_basis.copy()
        obj.parent=group
        PARTS.append(obj)
    return group


def side_plate(name,outline,inner_y,outer_y,material,bevel=.003):
    """Beveled extrusion of an exterior plate's X/Z silhouette."""
    size=len(outline)
    points=[(x,y,z) for y in (inner_y,outer_y) for x,z in outline]
    faces=[tuple(reversed(range(size))),tuple(range(size,2*size))]
    faces.extend((i,(i+1)%size,(i+1)%size+size,i+size) for i in range(size))
    return MESH(name,points,faces,material,bevel)


def shoulder_rest(side,wood,black,edge):
    # A shallow hooked profile, with the Y thickness of a shoulder pad.
    profile=[(-.969,1.28,.008),(-.956,1.315,.014),(-.942,1.37,.016),
             (-.942,1.44,.016),(-.951,1.496,.015),(-.986,1.538,.013),
             (-1.007,1.547,.005)]
    y=side*.122
    vertices=[]
    for x,z,r in profile:
        vertices.extend((x+r*math.cos(a*math.tau/12),y+1.65*r*math.sin(a*math.tau/12),z)
                        for a in range(12))
    faces=[tuple(reversed(range(12))),tuple(range(len(vertices)-12,len(vertices)))]
    faces.extend((i*12+j,i*12+(j+1)%12,(i+1)*12+(j+1)%12,(i+1)*12+j)
                 for i in range(len(profile)-1) for j in range(12))
    pad=MESH(f"Curved wooden shoulder rest {side}",vertices,faces,wood)
    for polygon in pad.data.polygons:
        polygon.use_smooth=len(polygon.vertices)==4
    LINE(f"Shoulder rest extension {side}",[(-.55,side*.024,1.575),
         (-.80,side*.041,1.536),(-.917,y,1.439),(-.943,y,1.439)],.008,black)
    CYL(f"Shoulder rest clamp {side}",(-.86,side*.093,1.486),(-.883,side*.102,1.468),.014,edge,sides=12)


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    PARTS.clear()
    ASSETS.mkdir(parents=True,exist_ok=True)
    REVIEW.mkdir(parents=True,exist_ok=True)
    black=art.material("DShK blued steel",(.031,.039,.038),.76,.37,True)
    edge=art.material("DShK exposed steel edges",(.12,.133,.127),.8,.33)
    dark=art.material("DShK bore and recesses",(.008,.010,.009),.4,.7)
    olive=art.material("DShK olive tripod and ammunition box",(.095,.109,.043),.40,.45,True)
    wood=art.material("DShK oiled wood",(.21,.093,.033),.0,.47,True)
    grain=wood.node_tree.nodes.get("Noise Texture")
    if grain:
        coordinates=wood.node_tree.nodes.new("ShaderNodeTexCoord")
        stretch=wood.node_tree.nodes.new("ShaderNodeVectorMath")
        stretch.operation="MULTIPLY"
        stretch.inputs[1].default_value=(2.4,4.3,.16)
        wood.node_tree.links.new(coordinates.outputs["Generated"],stretch.inputs[0])
        wood.node_tree.links.new(stretch.outputs[0],grain.inputs["Vector"])
    brass=art.material("DShK cartridge brass",(.52,.30,.085),.82,.28)
    copper=art.material("DShK projectile copper",(.37,.16,.065),.72,.32)
    links=art.material("DShK dark steel ammunition links",(.055,.065,.061),.7,.45)
    crew_materials=standard.materials(art)
    root=empty("DShK_M1938_ART_ROOT")
    start=len(PARTS)
    for i,(x,y) in enumerate(((.87,0),(-.49,-.69),(-.49,.69))):
        upper=(.06 if i==0 else -.04,y*.10,1.10)
        lower=(x,y,.027)
        top,foot=Vector(upper),Vector(lower)
        CYL(f"Tripod leg {i}",top,foot,.023,olive,r2=.019,sides=28)
        CYL(f"Tripod upper socket {i}",top,top.lerp(foot,.18),.039,olive,r2=.028,sides=28)
        CYL(f"Tripod hinge pin {i}",top+Vector((0,-.047,0)),top+Vector((0,.047,0)),.022,edge,sides=16)
        CYL(f"Tripod lower shoe sleeve {i}",top.lerp(foot,.88),foot,.025,olive,sides=20)
        shoe=side_plate(f"Tripod foot plate {i}",
            [(-.076,.003),(.10,.003),(.057,.017),(-.019,.045),(-.044,.028)],-.041,.041,olive,.005)
        shoe.location=(x,y,0)
        shoe.rotation_euler.z=math.atan2(y,x)
        latch=top.lerp(foot,.42)
        CYL(f"Tripod locking collar {i}",top.lerp(foot,.40),top.lerp(foot,.45),.029,olive)
        LINE(f"Tripod latch {i}",[latch,latch+Vector((-.04,0,.015)),latch+Vector((-.065,0,-.015))],.006,edge)
    for x in (-.101,.101):
        ring("Tripod carry eye",x,-.12,1.129,.030,.007,olive)
    for side in (-1,1):
        LINE("Tripod folding latch",[(.055,side*.095,1.139),(.093,side*.125,1.091),
             (.072,side*.133,1.045)],.008,olive)
    CYL("Tripod cast hinge hub",(0,0,1.066),(0,0,1.175),.108,olive,r2=.126,sides=40)
    CYL("Tripod azimuth bearing rim",(0,0,1.15),(0,0,1.20),.137,black,sides=48)
    CYL("Tripod bearing wear band",(0,0,1.179),(0,0,1.186),.138,edge,sides=48)
    primitive_parent(start,root)
    yaw=empty("DShK_AZIMUTH",root,(0,0,1.18))
    elevation=empty("DShK_ELEVATION",yaw,(0,0,PIVOT_Z-1.18))
    bpy.context.view_layer.update()
    cheek=[(-.133,1.191),(.104,1.191),(.05,1.267),(-.043,1.389),(-.10,1.4),(-.147,1.345)]
    for side in (-1,1):
        keep(side_plate("Tripod cast elevation yoke",cheek,side*.068,side*.097,olive,.009),yaw)
    start=len(PARTS)
    for side in (-1,1):
        points=[]
        for r in (.23,.27):
            points += [(-.02+r*math.cos(math.radians(a)),side*.115,PIVOT_Z+r*math.sin(math.radians(a)))
                       for a in range(195,366,5)]
        n=len(points)//2
        faces=[(j,j+1,n+j+1,n+j) for j in range(n-1)]
        obj=MESH(f"Cradle curved side plate {side}",points,faces,black)
        mod=obj.modifiers.new("Stamped cradle thickness","SOLIDIFY");mod.thickness=.012
        CYL(f"Cradle elevation trunnion {side}",(0,side*.10,PIVOT_Z),(0,side*.15,PIVOT_Z),.067,edge)
        LINE(f"Cradle triangulated support {side}",[(-.32,side*.11,1.26),(-.05,side*.11,1.42),(.13,side*.11,1.33)],.018,black)
    BOX("Cradle saddle",(-.12,0,1.25),(.50,.20,.055),black,.012)
    primitive_parent(start,elevation)
    recoil=empty("DShK_RECOIL_SLIDE",elevation)
    start=len(PARTS)
    receiver=[(-.662,1.414),(-.66,1.535),(-.602,1.564),(-.475,1.551),
              (-.33,1.566),(-.10,1.572),(.015,1.541),(.045,1.505),
              (.022,1.456),(-.088,1.437),(-.154,1.395),(-.537,1.388)]
    side_plate("DShK stepped receiver body",receiver,-.063,.063,black,.009)
    side_plate("DShK low stamped feed-cover exterior",
        [(-.44,1.558),(-.428,1.613),(-.386,1.638),(-.211,1.639),
         (-.188,1.622),(-.102,1.624),(-.063,1.596),(-.052,1.56)],
         -.078,.077,black,.012)
    side_plate("DShK lower deflector plate",
        [(-.50,1.401),(-.362,1.407),(-.371,1.344),(-.468,1.264),(-.494,1.278)],
        .045,.059,black,.006)
    for side in (-1,1):
        side_plate("Receiver pressed side panel",
            [(-.615,1.428),(-.611,1.526),(-.505,1.532),(-.449,1.501),(-.46,1.44),(-.51,1.418)],
            side*.063,side*.070,black,.004)
        side_plate("Receiver forward scalloped reinforcement",
            [(-.292,1.42),(-.32,1.446),(-.282,1.531),(-.252,1.567),
             (-.193,1.57),(-.208,1.51),(-.154,1.46),(-.091,1.459),(-.092,1.428)],
            side*.065,side*.086,black,.005)
        side_plate("Receiver front collar ear",
            [(-.094,1.421),(-.091,1.508),(-.039,1.562),(.009,1.55),(.035,1.518),(.016,1.447)],
            side*.052,side*.093,black,.005)
        LINE("Receiver lower folded edge",[(-.624,side*.070,1.415),(-.483,side*.075,1.404),
             (-.165,side*.075,1.412),(-.097,side*.075,1.439)],.0045,black)
        for x,z in ((-.59,1.473),(-.51,1.447),(-.304,1.447),(-.11,1.466),(-.037,1.53)):
            CYL("Receiver flush fastener",(x,side*.078,z),(x,side*.086,z),.008,edge,sides=12)
        CYL("Feed cover hinge pin",(-.091,side*.075,1.584),(-.091,side*.091,1.584),.013,black,sides=16)
        side_plate("Feed cover latch",
            [(-.337,1.598),(-.289,1.596),(-.303,1.534),(-.326,1.536)],
            side*.080,side*.090,black,.003)
    # An exterior dark opening and thin lips make the end of the visible belt legible.
    BOX("Belt entry shadow",(-.20,-.082,1.570),(.149,.009,.028),dark,.001)
    for z in (1.553,1.593):
        BOX("Belt entry lip",(-.20,-.102,z),(.172,.054,.008),black,.002)
    BOX("Receiver backplate",(-.652,0,1.48),(.030,.137,.135),black,.007)
    CYL("DShK barrel core",(.015,0,1.48),(1.06,0,1.48),.021,black,sides=32)
    for i in range(52):
        x=.035+i*.014
        CYL(f"Barrel cooling fin {i:02d}",(x,0,1.48),(x+.005,0,1.48),.034 if i>3 else .038,black,sides=24)
    CYL("Barrel forward collar",(.78,0,1.48),(.84,0,1.48),.028,edge)
    CYL("Gas tube under barrel",(-.03,0,1.414),(.84,0,1.414),.018,black,sides=20)
    CYL("Gas regulator housing",(.73,0,1.414),(.87,0,1.414),.024,black,sides=20)
    for x in (.16,.71):BOX("Barrel gas tube retaining bridge",(x,0,1.44),(.025,.06,.055),black,.004)
    # Narrow neck and flared outer webbing echo the first photo's silhouette.
    CYL("Muzzle shaped neck",(1.002,0,1.48),(1.062,0,1.48),.030,black,r2=.020,sides=32)
    ring("Muzzle widened front rim",1.143,0,1.48,.038,.009,black)
    ring("Muzzle front rim inner edge",1.138,0,1.48,.029,.005,black)
    for angle in (math.pi/2,math.pi/2+math.tau/3,math.pi/2+2*math.tau/3):
        c,s=math.cos(angle),math.sin(angle)
        CYL("Muzzle tapered exterior web",(1.048,.017*c,1.48+.017*s),
             (1.143,.037*c,1.48+.037*s),.0055,black,r2=.010,sides=10)
    CYL("Dark recessed muzzle face",(1.055,0,1.48),(1.061,0,1.48),.019,dark,sides=24)
    BOX("Front sight base",(.87,0,1.51),(.06,.05,.025),black,.004)
    LINE("Front sight protective ears",[(.87,-.027,1.52),(.87,-.027,1.655),(.87,.027,1.655),(.87,.027,1.52)],.0055,black)
    CYL("Front sight post",(.87,0,1.52),(.87,0,1.63),.0045,edge,sides=8)
    LINE("Rear ladder sight",[(-.45,-.023,1.60),(-.45,-.023,1.83),(-.45,.023,1.83),(-.45,.023,1.60)],.004,black)
    for z in (1.66,1.71,1.76):LINE("Rear sight graduation",[(-.451,-.023,z),(-.451,-.010,z)],.0015,edge)
    for side in (-1,1):
        CYL("Compact wooden rear grip",(-.713,side*.091,1.414),(-.719,side*.091,1.521),.011,wood,sides=20)
        for z in (1.411,1.523):
            CYL("Rear grip steel cap",(-.716,side*.091,z-.004),(-.716,side*.091,z+.004),.015,black,sides=20)
        LINE("Compact rear grip frame",[(-.645,side*.051,1.413),(-.713,side*.091,1.413),
             (-.719,side*.091,1.523),(-.647,side*.056,1.523)],.0065,black)
        shoulder_rest(side,wood,black,edge)
    BOX("Compact rear control nub",(-.704,0,1.462),(.019,.055,.031),black,.004)
    for i,r in enumerate((.034,.076,.118)):
        ring(f"AA concentric sight ring {i}",.16,0,1.814,r,.0023,black)
    LINE("AA sight horizontal crosshair",[(.16,-.118,1.814),(.16,.118,1.814)],.0017,black)
    LINE("AA sight vertical crosshair",[(.16,0,1.696),(.16,0,1.932)],.0017,black)
    BOX("AA sight projecting bracket",(.116,0,1.652),(.208,.033,.025),black,.005)
    CYL("AA sight lower swivel stem",(.16,0,1.652),(.16,0,1.699),.009,black)
    CYL("AA sight pivot",(.116,-.024,1.655),(.116,.024,1.655),.016,edge,sides=16)
    CYL("AA sight barrel saddle",(.196,0,1.48),(.236,0,1.48),.038,black,sides=28)
    LINE("AA sight bracket support",[(.217,0,1.507),(.207,0,1.602),(.122,0,1.65)],.009,black)
    for side in (-1,1):
        CYL("AA sight saddle fastener",(.216,side*.032,1.495),(.216,side*.041,1.495),.008,edge,sides=12)
    primitive_parent(start,recoil)
    muzzle=empty("DShK_MUZZLE",recoil,(1.154,0,1.48-PIVOT_Z))
    eject=empty("DShK_CASE_EJECT",recoil,(-.30,.065,1.38-PIVOT_Z))
    grips=[empty(f"DShK_GRIP_{side}",recoil,(-.716,side*.091,1.467-PIVOT_Z)) for side in (-1,1)]
    start=len(PARTS)
    BOX("Ammunition can lower shell",(-.26,-.58,1.09),(.32,.22,.20),olive,.010)
    for y in (-.685,-.475):
        BOX("Ammunition can upper wall",(-.26,y,1.228),(.32,.010,.076),olive,.004)
    for x in (-.415,-.105):
        BOX("Ammunition can upper end wall",(x,-.58,1.228),(.010,.209,.076),olive,.004)
    lid=BOX("Ammunition can lid tipped open",(-.26,-.478,1.333),(.33,.151,.016),olive,.005)
    lid.rotation_euler.x=.91
    for y in (-.697,-.463):
        BOX("Ammunition can rolled rim",(-.26,y,1.275),(.325,.012,.020),olive,.004)
    for x in (-.421,-.099):
        BOX("Ammunition can rolled rim",(x,-.58,1.275),(.012,.223,.020),olive,.004)
    for z in (1.055,1.185):
        BOX("Ammunition can pressed rib",(-.26,-.692,z),(.25,.013,.018),olive,.006)
    LINE("Ammunition can cradle rack",[(-.40,-.69,.97),(-.40,-.43,.97),(-.40,-.18,1.43)],.009,black)
    BOX("Ammunition can shallow interior shadow",(-.26,-.58,1.215),(.30,.20,.007),dark,.002)
    primitive_parent(start,elevation)
    templates=cartridge_template(brass,copper,links)
    belt=[instantiate(templates,f"LoadedBelt.{i:02d}",elevation)
          for i in range(VISIBLE_BELT_PITCHES+len(SHOTS)+1)]
    empty_templates=[o for o in templates if "steel loop" in o.name or "joining tab" in o.name]
    spent=[instantiate(empty_templates,f"EmptyBelt.{i:02d}",elevation) for i in range(24)]
    for obj in templates:
        PARTS.remove(obj);bpy.data.objects.remove(obj,do_unlink=True)
    gunner=crew("gunner",(-1.07,0,.92),0,crew_materials,root)
    loader=crew("loader",(-.30,-.94,.92),math.radians(62),crew_materials,root)
    yaw.rotation_euler.z=math.radians(0)
    elevation.rotation_euler.y=math.radians(-4)
    bpy.context.view_layer.update()
    update_belt(belt,spent,elevation,0,0,0)
    pose_arms(gunner,[o.matrix_world.translation for o in grips])
    pose_arms(loader,[elevation.matrix_world@belt_curve(u) for u in LOADER_SUPPORTS])
    # Root every remaining loose art object; the studio is built afterwards.
    for obj in PARTS:
        if obj!=root and obj.parent is None:keep(obj,root)
    scene,cameras=studio()
    return scene,{"root":root,"yaw":yaw,"elevation":elevation,"recoil":recoil,"muzzle":muzzle,"eject":eject,
        "grips":grips,"belt":belt,"spent":spent,"gunner":gunner,"loader":loader},cameras


def update_belt(belt,spent,elevation,fed,shift,time,frame=None):
    for j,obj in enumerate(belt):
        fraction=(j-len(SHOTS)+fed)/VISIBLE_BELT_PITCHES
        point,u=belt_point(fraction,shift)
        tangent=belt_curve(min(1,u+.001),shift)-belt_curve(max(0,u-.001),shift)
        obj.location=point
        obj.rotation_euler.x=math.atan2(tangent.z,tangent.y)
        # Each round has a single trip through the visible path. Fade across
        # the container lip and receiver shadow to hide the clipped ends.
        visibility=min(1,max(0,fraction/.045),max(0,(1-fraction)/.041))
        obj.scale=(max(.00001,visibility),)*3
        if frame is not None:
            for prop in ("location","rotation_euler","scale"):obj.keyframe_insert(prop,frame=frame)
    fade=1-smooth(6.2,7.0,time)
    for j,obj in enumerate(spent):
        travel=max(0,fed-j)
        z=1.58-min(travel*.026,.59)
        y=.19+.20*(1-math.exp(-travel*.16))
        obj.location=(-.12,y,z-PIVOT_Z)
        obj.rotation_euler.x=-math.pi/2
        obj.scale=(fade,)*3 if j<fed else (.00001,)*3
        if frame is not None:
            for prop in ("location","rotation_euler","scale"):obj.keyframe_insert(prop,frame=frame)


def studio():
    scene=bpy.context.scene
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=64
    scene.render.resolution_x=1400;scene.render.resolution_y=1000;scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"
    scene.view_settings.view_transform="AgX"
    floor=art.material("DShK studio floor",(.065,.082,.079),rough=.9)
    bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.003))
    bpy.context.object.name="STUDIO ground";bpy.context.object.data.materials.append(floor)
    world=bpy.data.worlds.new("DShK studio");scene.world=world;world.use_nodes=True
    world.node_tree.nodes["Background"].inputs[0].default_value=(.17,.20,.23,1)
    world.node_tree.nodes["Background"].inputs[1].default_value=.50
    for name,loc,power,size,color in (("Key",(2,-4,5),750,4,(1,.89,.74)),("Fill",(0,3,3),600,4,(.65,.78,1)),("Rim",(-3,0,4),900,3,(.8,.9,1))):
        data=bpy.data.lights.new("STUDIO "+name,"AREA");data.energy=power;data.size=size;data.color=color
        obj=bpy.data.objects.new("STUDIO "+name,data);scene.collection.objects.link(obj);obj.location=loc;aim(obj,(0,0,1))
    cameras={}
    for name,location,target,scale in (("context",(3.4,-5.6,3.2),(-.12,-.20,1.05),4.25),
        ("detail",(.79,-3.2,2.55),(-.23,-.34,1.46),1.83),
        ("ejection",(1.7,3.0,2.4),(-.05,.15,1.45),2.8),
        ("front",(5,0,2.5),(0,0,1.10),4.1),("side",(0,-6,2.2),(0,-.2,1.10),4.1)):
        data=bpy.data.cameras.new("DShK "+name+" camera");data.type="ORTHO";data.ortho_scale=scale
        camera=bpy.data.objects.new("DShK "+name+" camera",data);scene.collection.objects.link(camera)
        camera.location=location;aim(camera,target);cameras[name]=camera
    scene.camera=cameras["context"]
    return scene,cameras


def pulse(time):
    return max((min(1,(time-shot)*60)*math.exp(-max(0,time-shot-1/60)/.026)
                for shot in SHOTS if 0<=time-shot<.15),default=0)


def animate(scene,rig):
    scene.render.fps=FPS;scene.frame_start=0;scene.frame_end=END
    hand_errors=[]
    for frame in range(0,END+1,2):
        scene.frame_set(frame)
        t=frame/FPS
        kick=pulse(t)
        engage=smooth(.5,1.6,t)*(1-smooth(5.2,6.5,t))
        rig["yaw"].rotation_euler.z=math.radians(6)*math.sin(t*.7)*engage
        rig["elevation"].rotation_euler.y=math.radians(-4-16*engage-2.6*kick)
        rig["recoil"].location.x=-.029*kick
        for obj in (rig["yaw"],rig["elevation"]):obj.keyframe_insert("rotation_euler",frame=frame)
        rig["recoil"].keyframe_insert("location",frame=frame)
        fed=sum(smooth(shot,shot+.047,t) for shot in SHOTS)
        update_belt(rig["belt"],rig["spent"],rig["elevation"],fed,-.029*kick,t,frame)
        for role,actor in (("gunner",rig["gunner"]),("loader",rig["loader"])):
            actor["torso"].location.x=-.022*kick if role=="gunner" else -.004*kick
            actor["torso"].rotation_euler.y=math.radians(-4 if role=="gunner" else -2)-.012*kick
            actor["torso"].keyframe_insert("location",frame=frame)
            actor["torso"].keyframe_insert("rotation_euler",frame=frame)
        bpy.context.view_layer.update()
        hand_errors.append(pose_arms(rig["gunner"],[o.matrix_world.translation for o in rig["grips"]],frame))
        hand_errors.append(pose_arms(rig["loader"],[rig["elevation"].matrix_world@belt_curve(u,-.029*kick) for u in LOADER_SUPPORTS],frame))
    for obj in scene.objects:
        if obj.animation_data and obj.animation_data.action:linear_keys(obj)
    scene.frame_set(0)
    return max(hand_errors)


def smoke_puff(name,origin,velocity,birth,lifetime,mat,rng):
    obj=UV(name,origin,(1,1,1),mat)
    shape=Vector((rng.uniform(.8,1.2),rng.uniform(.8,1.2),rng.uniform(.8,1.1)))
    for frame in range(0,END+1,4):
        age=frame/FPS-birth;u=max(0,min(1,age/lifetime));active=0<=age<lifetime
        obj.location=origin+velocity*max(0,age)
        obj.color=(1,1,1,.40*math.sin(math.pi*u) if active else 0)
        obj.scale=shape*(.018+.13*u) if active else Vector((.00001,)*3)
        for prop in ("location","color","scale"):obj.keyframe_insert(prop,frame=frame)
    linear_keys(obj)


def effects(scene,rig):
    hot=emission("DShK white hot muzzle core",(1,.68,.24),10)
    flame=emission("DShK orange muzzle flash",(1,.20,.02),5)
    smoke=alpha_material("DShK grey smoke",(.30,.32,.33),rough=1,smoke=True);smoke.surface_render_method="BLENDED"
    brass=alpha_material("DShK spent brass",(.58,.32,.075),.8,.26)
    inside=alpha_material("DShK case mouth interior",(.09,.055,.025),.6,.6)
    flash=empty("DShK_FLASH",rig["muzzle"])
    for name,loc,size,mat in (("Muzzle hot core",(.07,0,0),(.11,.025,.025),hot),
                              ("Muzzle flame",(.18,0,0),(.22,.047,.040),flame),
                              ("Muzzle flame lobe",(.09,.025,.02),(.12,.027,.025),flame)):
        obj=UV(name,loc,size,mat);obj.parent=flash
    for frame in range(0,END+1):
        t=frame/FPS
        power=max((max(0,1-(t-s)/.042) for s in SHOTS if 0<=t-s<.042),default=0)
        flash.scale=(power,)*3;flash.keyframe_insert("scale",frame=frame)
    linear_keys(flash)
    profile=[(-.054,.0097),(-.051,.0097),(-.049,.0088),(.038,.0085),(.054,.0078),(.054,.0064),(.030,.0064)]
    n=20;vertices=[(r*math.cos(j*math.tau/n),r*math.sin(j*math.tau/n),z) for z,r in profile for j in range(n)]
    faces=[(i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j) for i in range(len(profile)-1) for j in range(n)]
    faces += [tuple(range(n-1,-1,-1)),tuple(range((len(profile)-1)*n,len(profile)*n))]
    template=MESH("DShK spent case 00",vertices,faces,brass)
    template.data.materials.append(inside)
    for p in template.data.polygons:
        if p.index>=5*n:p.material_index=1
        p.use_smooth=True
    rng=random.Random(1938)
    events=[]
    for i,shot in enumerate(SHOTS):
        scene.frame_set(round((shot+.018)*FPS))
        bpy.context.view_layer.update()
        origin=rig["eject"].matrix_world.translation.copy()
        rotation=rig["eject"].matrix_world.to_quaternion()
        velocity=rotation@Vector((-.25,rng.uniform(1.0,1.45),rng.uniform(-1.1,-.75)))
        case=template if i==0 else bpy.data.objects.new(f"DShK spent case {i:02d}",template.data)
        if i:scene.collection.objects.link(case);PARTS.append(case)
        spin=Vector((rng.uniform(8,14),rng.uniform(-13,-8),rng.uniform(5,10)))
        for frame in range(0,END+1,2):
            age=frame/FPS-shot-.018
            # Translate the existing bounce solver's .065 m floor to .012 m.
            position,ground_time,landed=case_position(origin+Vector((0,0,.053)),velocity,age)
            position.z-=.053
            case.location=position
            case.rotation_euler=Vector(rotation.to_euler())+spin*max(0,min(age,ground_time+.08))
            if landed:
                amount=smooth(ground_time,ground_time+.2,age)
                case.rotation_euler.x=case.rotation_euler.x*(1-amount)+math.pi/2*amount
            visible=(1-smooth(6.3,7.0,frame/FPS)) if age>=0 else 0
            case.color=(1,1,1,visible)
            for prop in ("location","rotation_euler","color"):case.keyframe_insert(prop,frame=frame)
        linear_keys(case)
        for side in (-1,1):
            source=rig["recoil"].matrix_world@Vector((-.22,side*.085,1.49-PIVOT_Z))
            smoke_puff(f"DShK receiver smoke {i:02d}.{side}",source,rotation@Vector((.05,side*.35,.20)),shot,.43,smoke,rng)
        source=rig["muzzle"].matrix_world.translation.copy()
        smoke_puff(f"DShK muzzle smoke {i:02d}",source,rotation@Vector((.45,.06,.16)),shot+.025,.42,smoke,rng)
        events.append({"shot":i+1,"fire_seconds":shot,"ejection_seconds":shot+.018,"origin_world_m":list(origin)})
    scene.frame_set(0)
    return events


def save_base(scene,rig):
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action="DESELECT")
    crew_bodies={rig[role]["body"] for role in ("gunner","loader")}
    for obj in PARTS:
        if obj in crew_bodies:
            continue
        group=obj if obj.type=="EMPTY" else obj.parent
        if group and group.name.startswith(("LoadedBelt.","EmptyBelt.")) and group.scale.x<.001:
            continue
        obj.select_set(True)
    temporary=[]
    for role in ("gunner","loader"):
        obj=standard.static_bake(rig[role]["body"],rig[role]["actor"])
        obj.select_set(True)
        temporary.append(obj)
    bpy.context.view_layer.objects.active=rig["root"]
    bpy.ops.export_scene.gltf(filepath=str(ASSETS/"DShK_M1938.glb"),use_selection=True,
        export_format="GLB",export_apply=True,export_animations=False,export_materials="EXPORT")
    for obj in temporary:bpy.data.objects.remove(obj,do_unlink=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"DShK_M1938.blend"))


def verify(scene,rig,events,error):
    assert len(events)==20
    assert len([o for o in scene.objects if o.name.startswith("Tripod leg ")])==3
    assert len([o for o in scene.objects if o.name.startswith("AA concentric sight ring ")])==3
    assert len([o for o in scene.objects if o.name.startswith("DShK spent case ")])==20
    assert len([o for o in scene.objects if o.name.startswith("DShK receiver smoke ")])==40
    assert len([o for o in scene.objects if o.name.startswith("Crew_") and o.name.endswith("_ROOT")])==2
    assert error<.035,error
    skinned_hand_errors=[]
    planted_feet={obj.name:obj.matrix_world.copy() for obj in scene.objects if obj.name.startswith("Tripod foot plate ")}
    for frame in (0,244,260,292,484,560,END):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        for actor in (rig["gunner"],rig["loader"]):
            assert len(actor["body"].data.vertices)>20000
            assert "RiverfrontUSInfantryArt.zip" in actor["body"]["source_asset"]
            evaluated=actor["body"].evaluated_get(bpy.context.evaluated_depsgraph_get())
            minimum=min((evaluated.matrix_world@Vector(v)).z for v in evaluated.bound_box)
            assert -.01<minimum<.02,minimum
        for name,matrix in planted_feet.items():
            assert max(abs(a-b) for ra,rb in zip(matrix,scene.objects[name].matrix_world) for a,b in zip(ra,rb))<.00001
        for side,grip in zip((-1,1),rig["grips"]):
            bone=rig["gunner"]["rig"].pose.bones["ForeR" if side<0 else "ForeL"]
            hand=rig["gunner"]["rig"].matrix_world@bone.matrix@Vector((0,-.255,0))
            skinned_hand_errors.append((hand-grip.matrix_world.translation).length)
    assert max(skinned_hand_errors)<.04,max(skinned_hand_errors)
    belt_positions=[]
    for frame in (240,245):
        scene.frame_set(frame);belt_positions.append(rig["belt"][len(SHOTS)+8].location.copy())
    belt_movement=(belt_positions[1]-belt_positions[0]).length
    assert belt_movement>.005,belt_movement
    empty_counts=[]
    for frame in (420,600):
        scene.frame_set(frame);empty_counts.append(sum(o.scale.x>.9 for o in rig["spent"]))
    assert empty_counts==[12,20],empty_counts
    scene.frame_set(242)
    sampled_recoil=abs(rig["recoil"].location.x)
    assert abs(sampled_recoil-.029)<.0001,sampled_recoil
    scene.frame_set(243)
    assert rig["recoil"].location.x<-.005
    assert sum(smooth(s,s+.047,5) for s in SHOTS)==20
    for frame in (0,END):
        scene.frame_set(frame)
        assert abs(rig["recoil"].location.x)<.00001
        assert bpy.data.objects["DShK_FLASH"].scale.x<.001
        assert all(o.color[3]<.001 for o in scene.objects if o.name.startswith(("DShK spent case ","DShK receiver smoke ","DShK muzzle smoke ")))
    record={"result":"PASS","source_fps":FPS,"video_fps":24,"duration_seconds":8,"shots":events,
        "maximum_crew_hand_reach_error_m":error,"maximum_skinned_gunner_hand_to_grip_error_m":max(skinned_hand_errors),
        "belt_cartridges_per_shot":1,"total_feed_steps":20,
        "peak_recoil_slide_m":.029,"authored_peak_pitch_kick_deg":2.6,"crew_source":"Tools/RiverfrontUSInfantryArt.zip; current standard infantry body, textured heads, covered helmets and equipment",
        "evaluated_motion_checks":{"result":"PASS","belt_link_movement_first_feed_step_m":belt_movement,
                                   "empty_belt_links_after_bursts":empty_counts,"sampled_recoil_slide_m":sampled_recoil},
        "checks":["three planted tripod legs","three concentric AA sight rings","two current standard infantry crew",
                  "twenty shot/ejection events","forty bilateral receiver puffs","one belt pitch per shot",
                  "pronounced recoil impulses","hands track grips and supported belt","clean effect loop endpoints"],
        "limits":"Standalone art, authored recoil and effects; representative exterior, no gameplay or functional weapon internals."}
    scene.frame_set(0)
    return record


def render(scene,camera,path,frame=None):
    scene.camera=camera
    if frame is not None:scene.frame_set(frame)
    scene.render.filepath=str(path)
    bpy.ops.render.render(write_still=True)


def main():
    parser=argparse.ArgumentParser();parser.add_argument("--samples",action="store_true");parser.add_argument("--render-existing",action="store_true")
    parser.add_argument("--view",choices=("context","detail"))
    parser.add_argument("--start-frame",type=int,default=0)
    parser.add_argument("--end-frame",type=int,default=END)
    args=parser.parse_args()
    if args.render_existing:
        bpy.ops.wm.open_mainfile(filepath=str(FIRING_SCENE))
        scene=bpy.context.scene
        cameras={name:bpy.data.objects[f"DShK {name} camera"] for name in ("context","detail","ejection")}
    else:
        scene,rig,cameras=build()
        save_base(scene,rig)
        for name in ("context","front","side","detail","ejection"):
            render(scene,cameras[name],REVIEW/f"dshk-static-{name}.png")
        error=animate(scene,rig)
        events=effects(scene,rig)
        record=verify(scene,rig,events,error)
        scene.render.resolution_x=1152;scene.render.resolution_y=720
        scene.eevee.taa_render_samples=32
        scene.render.use_motion_blur=True;scene.render.motion_blur_shutter=1.25
        scene.eevee.motion_blur_steps=4
        scene.camera=cameras["context"]
        bpy.ops.wm.save_as_mainfile(filepath=str(FIRING_SCENE))
        record["base_glb_sha256"]=hashlib.sha256((ASSETS/"DShK_M1938.glb").read_bytes()).hexdigest()
        record["animated_scene_sha256"]=hashlib.sha256(FIRING_SCENE.read_bytes()).hexdigest()
        (REVIEW/"model-animation-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
        render(scene,cameras["ejection"],REVIEW/"dshk-firing-ejection-292.png",292)
        print("DShK geometry and animation checks passed",flush=True)
    frames=(0,244,260,292,484,560,700) if args.samples else range(args.start_frame,args.end_frame,5)
    if not args.samples:
        scene.render.image_settings.file_format="JPEG"
        scene.render.image_settings.quality=97
    for name in ((args.view,) if args.view else ("context","detail")):
        folder=FRAMES/name;folder.mkdir(parents=True,exist_ok=True)
        for i,frame in enumerate(frames):
            camera=cameras["ejection"] if name=="detail" and frame>=420 else cameras[name]
            extension="png" if args.samples else "jpg"
            render(scene,camera,folder/f"frame-{frame//5:04d}.{extension}",frame)
            if args.samples:shutil.copy2(scene.render.filepath,REVIEW/f"dshk-firing-{name}-{frame:03d}.png")
            if i%24==0:print(f"DShK {name}: {i+1}/{len(frames)}",flush=True)


if __name__=="__main__":main()
