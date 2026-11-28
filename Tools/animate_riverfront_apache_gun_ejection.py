"""Add user-requested brass case ejection and bilateral grey receiver smoke.

Reads the approved gun scene, saves revision 02, and preserves prior reviews.
The case trajectory and smoke are authored art effects, tied to the shot schedule.
"""

import argparse
import json
import math
import random
import shutil
from pathlib import Path

import bpy
from mathutils import Vector

from animate_riverfront_apache import aim, linear_keys
from apache_shell_revision import refresh_current_shell
from animate_riverfront_apache_gun import empty, SHOT_TIMES
from create_riverfront_apache import material, mesh, uv

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/chain-gun-review-02"
FRAMES=ROOT/"Intermediate/ApacheGunReview02"
FPS=120
END=960
EJECTION_DELAY=.018
FLOOR=.065


def alpha_material(name,color,metal=0,rough=.6,smoke=False):
    mat=material(name,color,metal,rough)
    mat.surface_render_method="DITHERED"
    nodes=mat.node_tree.nodes
    links=mat.node_tree.links
    obj=nodes.new("ShaderNodeObjectInfo")
    alpha=obj.outputs["Alpha"]
    if smoke:
        # Fade the silhouette and vary density, avoiding a hard sphere outline.
        layer=nodes.new("ShaderNodeLayerWeight")
        invert=nodes.new("ShaderNodeMath")
        invert.operation="SUBTRACT"
        invert.inputs[0].default_value=1
        links.new(layer.outputs["Facing"],invert.inputs[1])
        noise=nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value=4
        noise.inputs["Detail"].default_value=2
        for factor in (invert.outputs[0],noise.outputs["Fac"]):
            multiply=nodes.new("ShaderNodeMath")
            multiply.operation="MULTIPLY"
            links.new(alpha,multiply.inputs[0])
            links.new(factor,multiply.inputs[1])
            alpha=multiply.outputs[0]
    links.new(alpha,nodes.get("Principled BSDF").inputs["Alpha"])
    return mat


def casing_template(brass,inside):
    # A tapered empty 113 mm case with an open mouth and a raised base rim.
    profile=[(-.0565,.020),(-.053,.020),(-.051,.0175),(.042,.0165),
             (.0565,.016),(.0565,.0135),(.030,.0135)]
    sides=24
    vertices=[(r*math.cos(i*math.tau/sides),r*math.sin(i*math.tau/sides),z)
              for z,r in profile for i in range(sides)]
    faces=[]
    for ring in range(len(profile)-1):
        for i in range(sides):
            j=(i+1)%sides
            faces.append((ring*sides+i,ring*sides+j,(ring+1)*sides+j,(ring+1)*sides+i))
    faces.extend([tuple(range(sides-1,-1,-1)),tuple(range((len(profile)-1)*sides,len(profile)*sides))])
    obj=mesh("SpentCase.00",vertices,faces,brass)
    obj.data.materials.append(inside)
    for i,polygon in enumerate(obj.data.polygons):
        polygon.material_index=1 if i>=5*sides and i<6*sides or i==len(faces)-1 else 0
        polygon.use_smooth=i<4*sides or 5*sides<=i<6*sides
    return obj


def case_position(origin,velocity,t):
    if t<0:
        return origin.copy(),0,False
    g=9.81
    hit=(velocity.z+math.sqrt(velocity.z**2+2*g*(origin.z-FLOOR)))/g
    if t<=hit:
        return origin+velocity*t+Vector((0,0,-.5*g*t*t)),hit,False
    ground=origin+velocity*hit+Vector((0,0,-.5*g*hit*hit))
    elapsed=t-hit
    bounce_v=-(velocity.z-g*hit)*.20
    bounce_duration=2*bounce_v/g
    bounce_time=min(elapsed,bounce_duration)
    ground+=Vector((velocity.x*.34*bounce_time,velocity.y*.34*bounce_time,
                    max(0,bounce_v*bounce_time-.5*g*bounce_time*bounce_time)))
    return ground,hit,True


def build():
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun01.blend"))
    refresh_current_shell()
    scene=bpy.context.scene
    recoil=bpy.data.objects["GunRecoil_SLIDE"]
    eject=empty("ChainGun_CASE_EJECT",recoil,(-.11,-.17,-.01))
    vents=[empty(f"ChainGun_SMOKE_{side}",recoil,(-.04,side*.17,.015)) for side in (-1,1)]
    brass=alpha_material("User requested brass cases",(.55,.30,.065),.80,.27)
    inner=alpha_material("Spent case dark interior",(.13,.075,.025),.65,.5)
    smoke=alpha_material("Receiver smoke neutral grey",(.24,.25,.27),rough=1,smoke=True)
    template=None
    rng=random.Random(302)
    events=[]
    puffs=[]
    for index,shot in enumerate(SHOT_TIMES):
        birth=shot+EJECTION_DELAY
        frame=birth*FPS
        scene.frame_set(math.floor(frame),subframe=frame%1)
        bpy.context.view_layer.update()
        origin=eject.matrix_world.translation.copy()
        rotation=eject.matrix_world.to_quaternion()
        velocity=rotation@Vector((rng.uniform(-.48,-.20),rng.uniform(-2.1,-1.65),rng.uniform(-.65,-.35)))
        spin=Vector((rng.uniform(9,16),rng.uniform(-15,-9),rng.uniform(5,11)))
        if template is None:
            case=casing_template(brass,inner)
            template=case
        else:
            case=bpy.data.objects.new(f"SpentCase.{index:02d}",template.data)
            scene.collection.objects.link(case)
        rest_angles=Vector((math.pi/2,rng.uniform(-.7,.7),rng.uniform(-math.pi,math.pi)))
        for keyframe in range(0,END+1,2):
            t=keyframe/FPS
            age=t-birth
            position,hit,landed=case_position(origin,velocity,age)
            case.location=position
            initial=Vector(rotation.to_euler())
            if age<0:
                case.rotation_euler=initial
            elif not landed:
                case.rotation_euler=initial+spin*age
            else:
                settle=max(0,min(1,(age-hit)/.32))
                turning=initial+spin*(hit+.12*(1-math.exp(-max(0,age-hit)*7)))
                case.rotation_euler=turning*(1-settle)+rest_angles*settle
            visibility=1 if age>=0 else 0
            visibility*=max(0,min(1,(7.1-t)/.6))
            case.color=(1,1,1,visibility)
            case.keyframe_insert("location",frame=keyframe)
            case.keyframe_insert("rotation_euler",frame=keyframe)
            case.keyframe_insert("color",frame=keyframe)
        linear_keys(case)
        _,ground_time,_=case_position(origin,velocity,0)
        events.append({"shot":index+1,"fire_seconds":shot,"ejection_seconds":birth,
            "ejection_origin_world_m":list(origin),"velocity_world_m_s":list(velocity),
            "ground_contact_seconds":birth+ground_time,"case_object":case.name})
        # Puffs detach from their moving gun-side emitters and spread briefly.
        for side,vent in zip((-1,1),vents):
            frame=shot*FPS
            scene.frame_set(math.floor(frame),subframe=frame%1)
            bpy.context.view_layer.update()
            point=vent.matrix_world.translation.copy()
            quat=vent.matrix_world.to_quaternion()
            drift=quat@Vector((-.16,side*1.25,-.20))
            puff=uv(f"ReceiverSmoke.{index:02d}.{side}",point,(1,1,1),smoke)
            puff.rotation_euler=quat.to_euler()
            life=.31+rng.uniform(-.015,.015)
            start=math.floor(shot*FPS)-2
            finish=math.ceil((shot+life)*FPS)+2
            keys=sorted(set([0,END]+list(range(start,finish+1))))
            for keyframe in keys:
                age=keyframe/FPS-shot
                u=max(0,min(1,age/life))
                active=0<=age<life
                radius=.055+.22*u
                puff.location=point+drift*max(0,min(age,life))
                puff.scale=(radius*.85,radius*1.35,radius*.82)
                puff.color=(1,1,1,.52*math.sin(math.pi*u)**.7 if active else 0)
                puff.keyframe_insert("location",frame=keyframe)
                puff.keyframe_insert("scale",frame=keyframe)
                puff.keyframe_insert("color",frame=keyframe)
            linear_keys(puff)
            puffs.append({"shot":index+1,"side":side,"start_seconds":shot,"life_seconds":life,
                          "origin_world_m":list(point),"object":puff.name})
    # Detail is the default view for inspecting the new small receiver effects.
    context=bpy.data.objects["Chain gun close camera"]
    context.name="Case ejection context camera"
    data=context.data.copy()
    detail=bpy.data.objects.new("Case ejection detail camera",data)
    scene.collection.objects.link(detail)
    detail.location=(11,-9,6.8)
    detail.data.ortho_scale=7.0
    aim(detail,(4.2,1.0,2.95))
    scene.camera=detail
    scene.frame_set(0)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun02.blend"))
    return scene,events,puffs,detail,context


def verify(scene,events,puffs):
    assert len(events)==13 and len(puffs)==26
    assert all({p["side"] for p in puffs if p["shot"]==i}=={-1,1} for i in range(1,14))
    assert all(abs(e["ejection_seconds"]-e["fire_seconds"]-EJECTION_DELAY)<1e-6 for e in events)
    samples=[]
    for event in events:
        obj=bpy.data.objects[event["case_object"]]
        scene.frame_set(round((event["ejection_seconds"]+.18)*FPS))
        assert obj.color[3]>.99
        assert obj.location.z<event["ejection_origin_world_m"][2]-.12
        samples.append({"case":obj.name,"airborne_position_m":list(obj.location)})
    for frame in (0,960):
        scene.frame_set(frame)
        assert all(bpy.data.objects[e["case_object"]].color[3]<.001 for e in events)
        assert all(bpy.data.objects[p["object"]].color[3]<.001 for p in puffs)
    for puff in puffs:
        scene.frame_set(round((puff["start_seconds"]+.12)*FPS))
        assert bpy.data.objects[puff["object"]].color[3]>.25
    info={"result":"PASS","source_fps":FPS,"video_fps":24,"duration_seconds":8,
        "case_length_m":.113,"case_count":13,"smoke_puff_count":26,
        "case_events":events,"smoke_events":puffs,"airborne_samples":samples,
        "checks":["one spent case per shot","smoke on both receiver sides per shot",
                  "case falls after ejection","effects active during firing","all added effects clear at loop ends"],
        "limits":"Brass finish and bilateral smoke are user-directed art choices. Authored trajectories and cleanup for the studio loop."}
    (REVIEW/"ejection-verification.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    print("Case ejection and bilateral smoke verification passed",flush=True)
    scene.frame_set(0)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--samples",action="store_true")
    parser.add_argument("--slow-detail",action="store_true",help="Render a quarter-speed receiver close-up from the saved revision")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    if args.slow_detail:
        bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun02.blend"))
        scene=bpy.context.scene
        scene.camera=bpy.data.objects["Case ejection detail camera"]
        scene.render.motion_blur_shutter=.625
        folder=FRAMES/"slow-detail"
        folder.mkdir(parents=True,exist_ok=True)
        indices=(0,48,96) if args.samples else range(144)
        for index in indices:
            frame=240+index*1.25
            scene.frame_set(math.floor(frame),subframe=frame%1)
            scene.render.filepath=str(folder/f"frame-{index:04d}.png")
            bpy.ops.render.render(write_still=True)
            if index in (0,48,96):
                shutil.copy2(scene.render.filepath,REVIEW/f"apache-gun-slow-detail-{index:03d}.png")
            if index%24==0:
                print(f"Quarter-speed detail: {index+1}/144",flush=True)
        return
    scene,events,puffs,detail,context=build()
    verify(scene,events,puffs)
    frames=(0,240,260,285,325,415) if args.samples else range(0,END,5)
    for view,camera in (("detail",detail),("context",context)):
        scene.camera=camera
        folder=FRAMES/view
        folder.mkdir(parents=True,exist_ok=True)
        for index,frame in enumerate(frames):
            scene.frame_set(frame)
            scene.render.filepath=str(folder/f"frame-{frame//5:04d}.png")
            bpy.ops.render.render(write_still=True)
            if frame in (0,240,260,285,325,415):
                shutil.copy2(scene.render.filepath,REVIEW/f"apache-gun-{view}-{frame:03d}.png")
            if index%24==0:
                print(f"{view}: {index+1}/{len(frames)}",flush=True)
    print("Brass and grey receiver smoke review rendered",flush=True)


if __name__=="__main__":
    main()
