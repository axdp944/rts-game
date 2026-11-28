"""Animate the approved Apache in a separate, editable hover review scene.

The 120 Hz source timeline keeps the fast tail rotor well sampled. Render every
fifth source frame for 24 fps video, using a 1/48 second shutter. This leaves the
accepted static Blender/GLB files untouched. Use --samples for a quick visual QA.
"""

import argparse
import json
import math
from pathlib import Path

import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/hover-review-01"
FRAMES=ROOT/"Intermediate/ApacheHoverReview01"
SOURCE_FPS=120
VIDEO_FPS=24
SECONDS=8
MAIN_RPM=285
TAIL_RPM=1350
END=SOURCE_FPS*SECONDS


def aim(obj,point):
    obj.rotation_euler=(Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()


def linear_keys(obj):
    action=obj.animation_data.action
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:
                        key.interpolation="LINEAR"


def build_animation():
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache.blend"))
    scene=bpy.context.scene
    scene.render.fps=SOURCE_FPS
    scene.frame_start=0
    scene.frame_end=END
    scene.render.frame_map_old=100
    scene.render.frame_map_new=100
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=32
    scene.render.use_motion_blur=True
    scene.render.motion_blur_shutter=SOURCE_FPS/(VIDEO_FPS*2)
    scene.render.motion_blur_position="CENTER"
    scene.eevee.motion_blur_steps=8
    scene.eevee.motion_blur_max=512
    scene.render.resolution_x=1152
    scene.render.resolution_y=768
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"
    scene.render.image_settings.color_mode="RGB"
    root=bpy.data.objects["AH64_Apache_ART_ROOT"]
    main=bpy.data.objects["MainRotor_PIVOT"]
    tail=bpy.data.objects["TailRotor_PIVOT"]
    flight=bpy.data.objects.new("FlightMotion_ROOT",None)
    scene.collection.objects.link(flight)
    flight.location=(-.4,0,2.5)
    bpy.context.view_layer.update()
    root.parent=flight
    root.matrix_parent_inverse=flight.matrix_world.inverted()
    # Pad the curves beyond the loop so shutter samples at the ends are valid.
    for frame in range(-5,END+6):
        t=frame/SOURCE_FPS
        phase=math.tau*t/SECONDS
        flight.location=(-.4+.55*math.sin(phase),.32*(1-math.cos(phase)),
                         5.0+.075*math.sin(2*phase)+.025*math.sin(3*phase))
        flight.rotation_euler=(math.radians(4)*math.cos(phase),
                               math.radians(.85)*math.sin(2*phase),
                               math.radians(22)*math.sin(phase))
        flight.keyframe_insert("location",frame=frame,group="Hover position")
        flight.keyframe_insert("rotation_euler",frame=frame,group="Hover attitude")
    for rotor,axis,rpm,direction in ((main,2,MAIN_RPM,1),(tail,1,TAIL_RPM,-1)):
        # Source sampling interval is below 180 degrees even for the tail rotor.
        for frame in range(-5,END+6):
            rotor.rotation_euler[axis]=direction*math.tau*rpm/60*frame/SOURCE_FPS
            rotor.keyframe_insert("rotation_euler",index=axis,frame=frame,group="Continuous rotor speed")
        linear_keys(rotor)
    linear_keys(flight)
    for frame,label in [(0,"Hover loop begins"),(240,"Gentle turn: left"),
                         (480,"Return through center"),(720,"Gentle turn: right"),(960,"Loop seam")]:
        scene.timeline_markers.new(label,frame=frame)
    # A restrained ground reference makes height, drift and banking readable.
    floor=bpy.data.objects.get("STUDIO ground")
    if floor:
        floor.location.z=-.03
    hero=bpy.data.objects["Review camera"]
    hero.name="Hover close camera"
    hero.location=(14,-21,12)
    hero.data.ortho_scale=21.0
    aim(hero,(-1.5,0,4.9))
    data=hero.data.copy()
    tactical=bpy.data.objects.new("Hover tactical camera",data)
    scene.collection.objects.link(tactical)
    tactical.location=(20,-30,39)
    tactical.data.ortho_scale=37
    aim(tactical,(-1.5,0,4.7))
    scene.camera=hero
    scene.frame_set(0)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache_Hover01.blend"))
    return scene,flight,main,tail,hero,tactical


def verify(scene,flight,main,tail):
    measurements=[]
    for frame in (0,240,480,720,960):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        measurements.append({"frame":frame,"seconds":frame/SOURCE_FPS,
            "motion_origin_m":list(flight.location),"attitude_deg":[math.degrees(x) for x in flight.rotation_euler],
            "main_angle_rad":main.rotation_euler.z,"tail_angle_rad":tail.rotation_euler.y})
    first,last=measurements[0],measurements[-1]
    assert max(abs(a-b) for a,b in zip(first["motion_origin_m"],last["motion_origin_m"]))<1e-5
    assert max(abs(a-b) for a,b in zip(first["attitude_deg"],last["attitude_deg"]))<1e-4
    for name,rpm in (("main_angle_rad",MAIN_RPM),("tail_angle_rad",TAIL_RPM)):
        turns=abs(last[name]-first[name])/math.tau
        assert abs(turns-rpm/60*SECONDS)<1e-3
        assert abs(turns-round(turns))<1e-3
    # Track tire clearance through the full motion, not only at review frames.
    wheels=[o for o in bpy.data.objects if "Main landing wheel tire" in o.name]
    minimum=1e9
    for frame in range(0,END+1,5):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        for wheel in wheels:
            minimum=min(minimum,min((wheel.matrix_world@Vector(p)).z for p in wheel.bound_box))
    assert len(wheels)==2 and minimum>1.8
    info={"result":"PASS","duration_seconds":SECONDS,"source_fps":SOURCE_FPS,"video_fps":VIDEO_FPS,
        "main_rotor_rpm":MAIN_RPM,"tail_rotor_rpm":TAIL_RPM,
        "shutter_seconds":1/(VIDEO_FPS*2),"minimum_main_tire_clearance_m":minimum,
        "checks":["continuous rotor speed","body loop seam","integer rotor turns at loop seam","wheel clearance throughout motion"],
        "samples":measurements,
        "limits":"Authored animation, not flight dynamics. Rotor speeds rounded slightly from the reference to close the 8-second loop."}
    (REVIEW/"animation-verification.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    print("Hover animation verification passed",flush=True)
    scene.frame_set(0)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--samples",action="store_true",help="Render only three review poses per camera")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    scene,flight,main_rotor,tail_rotor,hero,tactical=build_animation()
    verify(scene,flight,main_rotor,tail_rotor)
    frames=(0,240,480) if args.samples else range(0,END,5)
    for name,camera in (("close",hero),("tactical",tactical)):
        scene.camera=camera
        folder=FRAMES/name
        folder.mkdir(parents=True,exist_ok=True)
        for i,frame in enumerate(frames):
            scene.frame_set(frame)
            scene.render.filepath=str(folder/f"frame-{frame//5:04d}.png")
            bpy.ops.render.render(write_still=True)
            if frame in (0,240,480):
                import shutil
                shutil.copy2(scene.render.filepath,REVIEW/f"apache-hover-{name}-{frame//120:02d}s.png")
            if i%24==0:
                print(f"{name}: {i+1}/{len(frames)}",flush=True)
    # A closer pose exposes the small tail rotor's blur against the backdrop.
    camera_data=hero.data.copy()
    camera=bpy.data.objects.new("Tail rotor review camera",camera_data)
    scene.collection.objects.link(camera)
    camera.location=(-7,-12,9)
    camera.data.ortho_scale=5.2
    aim(camera,(-8.3,0,6.7))
    scene.camera=camera
    scene.frame_set(120)
    scene.render.filepath=str(REVIEW/"apache-hover-tail-detail.png")
    bpy.ops.render.render(write_still=True)
    print("Hover review rendering complete",flush=True)


if __name__=="__main__":
    main()
