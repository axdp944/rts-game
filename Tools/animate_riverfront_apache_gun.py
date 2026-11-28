"""Standalone Apache gun-animation review, built on the approved hover scene.

The short range and projectile display speed are authored for visual review.
All flash, recoil, round flight and impact events share one shot schedule.
No gameplay, weapon balance, Unreal assets, or approved baseline files change.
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
from create_riverfront_apache import box, cylinder, material, uv

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/chain-gun-review-01"
FRAMES=ROOT/"Intermediate/ApacheGunReview01"
FPS=120
SECONDS=8
END=FPS*SECONDS
RATE=625
SHOT_TIMES=[2+i*60/RATE for i in range(13)]
TARGET=Vector((19,2,.055))
DISPLAY_SPEED=90.0


def parent_keep_world(obj,parent):
    bpy.context.view_layer.update()
    world=obj.matrix_world.copy()
    obj.parent=parent
    obj.matrix_parent_inverse=parent.matrix_world.inverted()
    obj.matrix_world=world


def empty(name,parent=None,loc=(0,0,0)):
    obj=bpy.data.objects.new(name,None)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent=parent
    obj.location=loc
    return obj


def emission(name,color,strength):
    mat=material(name,color,rough=.5)
    node=mat.node_tree.nodes.get("Principled BSDF")
    node.inputs["Emission Color"].default_value=(*color,1)
    node.inputs["Emission Strength"].default_value=strength
    return mat


def dust_material():
    mat=material("Fine impact dust",(.21,.15,.095),rough=1)
    mat.surface_render_method="DITHERED"
    info=mat.node_tree.nodes.new("ShaderNodeObjectInfo")
    mat.node_tree.links.new(info.outputs["Alpha"],mat.node_tree.nodes.get("Principled BSDF").inputs["Alpha"])
    return mat


def smooth(a,b,t):
    u=max(0,min(1,(t-a)/(b-a)))
    return u*u*(3-2*u)


def pulse(t):
    return max((math.exp(-(t-s)/.026) for s in SHOT_TIMES if 0<=t-s<.12),default=0)


def key_scale(obj,frame,scale):
    obj.scale=scale
    obj.keyframe_insert("scale",frame=frame)


def build():
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_Hover01.blend"))
    refresh_current_shell()
    scene=bpy.context.scene
    scene.render.resolution_x=1280
    scene.render.resolution_y=800
    scene.eevee.taa_render_samples=32
    yaw=bpy.data.objects["ChinGun_PIVOT"]
    root=bpy.data.objects["AH64_Apache_ART_ROOT"]
    scene.frame_set(0)
    # Keep the azimuth bearing fixed to the fuselage. Elevation and recoil are
    # nested below the existing yaw pivot; the single barrel never spins.
    for obj in list(yaw.children):
        if obj.name.startswith("Gun azimuth bearing"):
            parent_keep_world(obj,root)
    pitch=empty("GunElevation_PIVOT",yaw,(0,0,-.21))
    bpy.context.view_layer.update()
    for obj in list(yaw.children):
        if obj!=pitch and not obj.name.startswith("Ammunition flexible chute"):
            parent_keep_world(obj,pitch)
    recoil=empty("GunRecoil_SLIDE",pitch,(.21,0,-.02))
    bpy.context.view_layer.update()
    for obj in list(pitch.children):
        if obj.name.startswith(("Chain gun receiver","Single chain gun barrel","Gun muzzle")):
            parent_keep_world(obj,recoil)
    muzzle=empty("ChainGun_MUZZLE",recoil,(1.63,0,-.044))
    muzzle.rotation_euler.y=math.atan2(.06,1.30)
    # Gun tracks the world-space target as the aircraft hovers and turns.
    for frame in range(-5,END+6):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        t=frame/FPS
        engagement=smooth(.45,1.55,t)*(1-smooth(4.7,6.45,t))
        local=root.matrix_world.inverted()@TARGET
        delta=local-Vector((3.12,0,1.08))
        azimuth=math.atan2(delta.y,delta.x)
        elevation=math.atan2(-delta.z,math.hypot(delta.x,delta.y))-math.atan2(.06,1.30)
        yaw.rotation_euler.z=azimuth*engagement
        pitch.rotation_euler.y=elevation*engagement
        recoil.location.x=.21-.018*pulse(t)
        yaw.keyframe_insert("rotation_euler",index=2,frame=frame,group="Target tracking")
        pitch.keyframe_insert("rotation_euler",index=1,frame=frame,group="Target tracking")
        recoil.keyframe_insert("location",index=0,frame=frame,group="Firing recoil")
    for obj in (yaw,pitch,recoil):
        linear_keys(obj)
    # Small luminous muzzle core with two tapered, irregular flame lobes.
    hot=emission("Muzzle white hot core",(1,.69,.22),12)
    flame=emission("Muzzle amber flame",(1,.22,.025),5)
    tracer=emission("Visible round warm streak",(1,.43,.075),7)
    flash=empty("ChainGun_FLASH",muzzle,(.035,0,0))
    for name,loc,scale,mat in [
        ("Muzzle core",(.09,0,0),(.15,.045,.045),hot),
        ("Muzzle flame",(.23,0,0),(.26,.065,.057),flame),
        ("Muzzle lobe",(.12,.034,.028),(.16,.036,.030),flame)]:
        obj=uv(name,loc,scale,mat)
        obj.parent=flash
        obj.location=loc
    data=bpy.data.lights.new("Muzzle pulse light","POINT")
    data.color=(1,.38,.08)
    data.shadow_soft_size=.20
    light=bpy.data.objects.new("Muzzle pulse light",data)
    scene.collection.objects.link(light)
    light.parent=muzzle
    light.location=(.12,0,0)
    for frame in range(-5,END+6):
        t=frame/FPS
        glow=max((max(0,1-(t-s)/.036) for s in SHOT_TIMES if 0<=t-s<.036),default=0)
        key_scale(flash,frame,(glow,)*3)
        data.energy=45*glow
        data.keyframe_insert("energy",frame=frame)
    linear_keys(flash)
    # A small, unoccupied ground marker makes the exact impact point observable.
    concrete=material("Target patch concrete",(.16,.17,.15),rough=.9)
    paint=material("Target ring paint",(.58,.50,.30),rough=.9)
    box("Ground target slab",(TARGET.x,TARGET.y,-.005),(3.0,3.0,.08),concrete,.05)
    for radius in (.55,1.15):
        bpy.ops.mesh.primitive_torus_add(major_radius=radius,minor_radius=.023,
            major_segments=64,minor_segments=6,location=(TARGET.x,TARGET.y,.042))
        bpy.context.object.name="Ground target reference ring"
        bpy.context.object.data.materials.append(paint)
    for offset in (-1,1):
        box("Target corner paint",(TARGET.x+offset*1.35,TARGET.y,.041),(.055,2.75,.006),paint,.001)
    dust=dust_material()
    grit=material("Ejected earth",(.10,.075,.045),rough=.98)
    impact_light=emission("Brief impact spark",(1,.43,.10),5)
    rng=random.Random(230)
    events=[]
    for index,shot in enumerate(SHOT_TIMES):
        scene.frame_set(int(shot*FPS),subframe=(shot*FPS)%1)
        bpy.context.view_layer.update()
        origin=muzzle.matrix_world.translation.copy()
        hit=TARGET+Vector((rng.uniform(-.35,.35),rng.uniform(-.35,.35),.0))
        delta=hit-origin
        distance=delta.length
        direction=delta.normalized()
        travel=distance/DISPLAY_SPEED
        impact=shot+travel
        ray=direction.to_track_quat("Z","Y").to_euler()
        obj=cylinder(f"Visible round {index:02d}",(-.22,0,0),(.22,0,0),.027,tracer,sides=8)
        obj.rotation_euler=ray
        for frame in range(-5,END+6):
            t=frame/FPS
            u=(t-shot)/travel
            obj.location=origin+delta*max(0,min(1,u))
            obj.keyframe_insert("location",frame=frame)
            key_scale(obj,frame,(1,1,1) if 0<=u<1 else (.0001,)*3)
        linear_keys(obj)
        spark=uv(f"Impact spark {index:02d}",hit,(.15,.15,.10),impact_light)
        for frame in range(-5,END+6):
            dt=frame/FPS-impact
            strength=max(0,1-dt/.05) if dt>=0 else 0
            key_scale(spark,frame,(strength,)*3)
        linear_keys(spark)
        for puff in range(3):
            obj=uv(f"Dust {index:02d}.{puff}",hit,(1,1,1),dust)
            dx,dy=rng.uniform(-.55,.55),rng.uniform(-.55,.55)
            lifetime=.44+.08*puff
            for frame in range(-5,END+6):
                dt=frame/FPS-impact
                u=max(0,min(1,dt/lifetime))
                active=0<=dt<lifetime
                size=(.08+.40*u) if active else .0001
                obj.location=hit+Vector((dx*u,dy*u,.07+.35*u))
                obj.color=(1,1,1,.23*math.sin(math.pi*u) if active else 0)
                obj.keyframe_insert("location",frame=frame)
                obj.keyframe_insert("color",frame=frame)
                key_scale(obj,frame,(size*1.25,size,size*.80))
            linear_keys(obj)
        for particle in range(3):
            obj=uv(f"Grit {index:02d}.{particle}",hit,(.027,.020,.020),grit)
            dx,dy=rng.uniform(-.6,.6),rng.uniform(-.6,.6)
            for frame in range(-5,END+6):
                dt=frame/FPS-impact
                u=max(0,min(1,dt/.42))
                active=0<=dt<.42
                obj.location=hit+Vector((dx*u,dy*u,.02+.42*math.sin(math.pi*u)))
                obj.keyframe_insert("location",frame=frame)
                key_scale(obj,frame,(1,)*3 if active else (.0001,)*3)
            linear_keys(obj)
        bore=muzzle.matrix_world.to_quaternion()@Vector((1,0,0))
        angular_error=math.degrees(bore.angle(direction))
        events.append({"shot":index+1,"fire_seconds":shot,"impact_seconds":impact,
            "muzzle_world_m":list(origin),"impact_world_m":list(hit),"travel_seconds":travel,
            "bore_to_round_angle_deg":angular_error})
    # These two cameras separate weapon detail from the complete firing path.
    close=bpy.data.objects["Hover close camera"]
    close.name="Chain gun close camera"
    close.location=(13,-17,10)
    close.data.ortho_scale=18.5
    aim(close,(2.0,0,3.9))
    tactical=bpy.data.objects["Hover tactical camera"]
    tactical.name="Chain gun tactical camera"
    tactical.location=(27,-38,36)
    tactical.data.ortho_scale=40
    aim(tactical,(4.6,1,2.5))
    scene.timeline_markers.clear()
    for sec,label in ((0,"Rest"),(.45,"Acquire target"),(2,"13 round burst"),(3.35,"Cease fire"),(4.7,"Return to rest"),(8,"Loop seam")):
        scene.timeline_markers.new(label,frame=round(sec*FPS))
    scene.camera=close
    scene.frame_set(0)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun01.blend"))
    return scene,yaw,pitch,recoil,muzzle,flash,events,close,tactical


def verify(scene,yaw,pitch,recoil,flash,events):
    assert len(events)==13
    assert max(abs(b["fire_seconds"]-a["fire_seconds"]-60/RATE) for a,b in zip(events,events[1:]))<1e-6
    assert all(e["impact_seconds"]>e["fire_seconds"] for e in events)
    assert all(e["bore_to_round_angle_deg"]<3 for e in events)
    samples=[]
    for frame in (0,120,240,360,600,960):
        scene.frame_set(frame)
        samples.append({"frame":frame,"yaw_deg":math.degrees(yaw.rotation_euler.z),
            "elevation_deg":math.degrees(pitch.rotation_euler.y),"recoil_x_m":recoil.location.x,
            "flash_scale":flash.scale.x})
    assert abs(samples[0]["yaw_deg"]-samples[-1]["yaw_deg"])<1e-5
    assert abs(samples[0]["elevation_deg"]-samples[-1]["elevation_deg"])<1e-5
    assert samples[2]["recoil_x_m"]<.20
    info={"result":"PASS","shots":events,"pose_samples":samples,"source_fps":FPS,"video_fps":24,
        "duration_seconds":SECONDS,"firing_rate_per_minute":RATE,"projectile_display_speed_m_s":DISPLAY_SPEED,
        "checks":["shared shot schedule","13 rounds at reference cadence","muzzle alignment within 3 degrees including spread",
                  "positive flight time before impact","recoil present at firing","gun returns to rest"],
        "limits":"Compressed review range and slowed visible rounds. Authored visual effects, not ballistics or gameplay."}
    (REVIEW/"gun-animation-verification.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    print("Gun animation/event verification passed",flush=True)
    scene.frame_set(0)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--samples",action="store_true")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    scene,yaw,pitch,recoil,muzzle,flash,events,close,tactical=build()
    verify(scene,yaw,pitch,recoil,flash,events)
    frames=(0,240,260,285,385) if args.samples else range(0,END,5)
    for view,camera in (("close",close),("tactical",tactical)):
        scene.camera=camera
        folder=FRAMES/view
        folder.mkdir(parents=True,exist_ok=True)
        for i,frame in enumerate(frames):
            scene.frame_set(frame)
            scene.render.filepath=str(folder/f"frame-{frame//5:04d}.png")
            bpy.ops.render.render(write_still=True)
            if frame in (0,240,260,285,385):
                shutil.copy2(scene.render.filepath,REVIEW/f"apache-gun-{view}-{frame:03d}.png")
            if i%24==0:
                print(f"{view}: {i+1}/{len(frames)}",flush=True)
    print("Chain gun preview rendering complete",flush=True)


if __name__=="__main__":
    main()
