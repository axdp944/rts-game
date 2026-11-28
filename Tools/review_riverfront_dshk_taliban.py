"""Replace the DShK team with the approved wardrobe studies and review crew alignment."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import shutil

import bpy
from mathutils import Quaternion,Vector

from animate_riverfront_apache import aim,linear_keys
from create_riverfront_dshk import PIVOT_Z
from dshk_taliban_crew import SIDES,UP,create,feet_for,pose,shoulder_offsets
from dshk_standard_crew import static_bake

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/DShK-M1938"
BASELINE=ASSETS/"Revisions/SecondPass02"
REVIEW=ROOT/"ReferenceArchive/Riverfront/DShK-M1938/review-03"
FRAMES=ROOT/"Intermediate/DShKReview03"
FIRING=ASSETS/"DShK_M1938_Fire03.blend"
END=960
SUPPORT_CENTER=Vector((-.948,0,1.423-PIVOT_Z))
SAMPLE_FRAMES=(0,144,242,485,840)


def backup():
    BASELINE.mkdir(parents=True,exist_ok=True)
    for filename in ("DShK_M1938.blend","DShK_M1938.glb","model-info.json","source-provenance.json"):
        path=BASELINE/filename
        if not path.exists():
            shutil.copy2(ASSETS/filename,path)


def setup(source):
    bpy.ops.wm.open_mainfile(filepath=str(source))
    scene=bpy.context.scene
    scene.frame_set(0)
    root=bpy.data.objects["DShK_M1938_ART_ROOT"]
    for role in ("gunner","loader"):
        old=bpy.data.objects[f"Crew_{role}_ROOT"]
        for obj in reversed(old.children_recursive):
            bpy.data.objects.remove(obj,do_unlink=True)
        bpy.data.objects.remove(old,do_unlink=True)
    gunner=create("gunner","turban",root)
    loader=create("loader","pakol",root)
    gunner["feet"]=feet_for(gunner,(-1.13,0,0),0,((.13,.159),(-.12,-.172)))
    loader["yaw"]=math.radians(62)
    loader["feet"]=feet_for(loader,(-.44,-1.09,0),loader["yaw"],((.115,.19),(.03,-.19)))
    rig={name:bpy.data.objects["DShK_"+name.upper()] for name in ("azimuth","elevation","recoil_slide")}
    rig["grips"]={side:bpy.data.objects[f"DShK_GRIP_{sign}"] for side,sign in zip(SIDES,(1,-1))}
    rig["gunner"]=gunner
    rig["loader"]=loader
    return scene,root,rig


def pose_team(rig,frame=None):
    recoil=rig["recoil_slide"]
    yaw=rig["azimuth"].rotation_euler.z
    elevation=-rig["elevation"].rotation_euler.y
    torso=Quaternion(UP,yaw)@Quaternion((0,1,0),.11+.52*elevation)
    gunner=rig["gunner"]
    rest_center=sum((gunner["rest"][side+"Arm"]+shoulder_offsets(gunner,side) for side in SIDES),Vector())/2
    contact=recoil.matrix_world@SUPPORT_CENTER
    hip=contact-torso@(rest_center-gunner["rest"]["Hips"])
    grips={side:obj.matrix_world.translation.copy() for side,obj in rig["grips"].items()}
    pose(gunner,hip,torso,gunner["feet"],yaw,grips,frame)
    # The loader stays low next to the can, letting the animated belt run clear.
    loader=rig["loader"]
    crouch=Quaternion(UP,loader["yaw"])@Quaternion((0,1,0),.57)
    pose(loader,Vector((-.49,-1.12,.602)),crouch,loader["feet"],loader["yaw"],frame=frame)
    return hip


def add_cameras(scene):
    for name,location,target,scale in (
        ("context",(3.0,-6.5,2.75),(-.18,-.26,1.02),4.18),
        ("profile",(-.15,-6.5,2.05),(-.20,-.24,1.02),4.06),
        ("opposite",(1.65,4.0,2.4),(-.22,.04,1.06),3.9),
        ("shoulder",(-2.2,4.2,2.17),(-.74,.04,1.22),2.2),
    ):
        camera=bpy.data.objects.get(f"DShK {name} camera")
        if camera is None:
            data=bpy.data.cameras.new(f"DShK {name} camera")
            camera=bpy.data.objects.new(data.name,data)
            scene.collection.objects.link(camera)
        camera.location=location
        aim(camera,target)
        camera.data.type="ORTHO"
        camera.data.ortho_scale=scale
    scene.camera=bpy.data.objects["DShK context camera"]


def export_static():
    scene,root,rig=setup(BASELINE/"DShK_M1938.blend")
    bpy.context.view_layer.update()
    pose_team(rig)
    bpy.context.view_layer.update()
    add_cameras(scene)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action="DESELECT")
    for obj in [root,*root.children_recursive]:
        if obj.type=="ARMATURE" or any(p["rig"]==obj.parent for p in (rig["gunner"],rig["loader"])):
            continue
        group=obj if obj.type=="EMPTY" else obj.parent
        if group and group.name.startswith(("LoadedBelt.","EmptyBelt.")) and group.scale.x<.001:
            continue
        obj.select_set(True)
    baked=[static_bake(rig[role]["body"],root) for role in ("gunner","loader")]
    for body in baked:
        body.select_set(True)
    bpy.context.view_layer.objects.active=root
    bpy.ops.export_scene.gltf(filepath=str(ASSETS/"DShK_M1938.glb"),use_selection=True,
        export_format="GLB",export_apply=True,export_animations=False,export_materials="EXPORT")
    for body in baked:
        bpy.data.objects.remove(body,do_unlink=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"DShK_M1938.blend"))


def verify(scene,rig,heights):
    shoulder_error=0
    hand_error=0
    feet_error=0
    limb_error=0
    gunner=rig["gunner"]
    for frame in range(END+1):
        scene.frame_set(frame)
        transform=rig["recoil_slide"].matrix_world.inverted()
        for side,sign in zip(SIDES,(1,-1)):
            bone=gunner["rig"].pose.bones[side+"Arm"]
            front_offset=shoulder_offsets(gunner,side)
            # Recover the shoulder's forward face from its joint position and torso.
            yaw=rig["azimuth"].rotation_euler.z
            elevation=-rig["elevation"].rotation_euler.y
            torso=Quaternion(UP,yaw)@Quaternion((0,1,0),.11+.52*elevation)
            shoulder=transform@(bone.head+torso@front_offset)
            reference=SUPPORT_CENTER+Vector((0,sign*.122,0))
            shoulder_error=max(shoulder_error,(shoulder-reference).length)
            wrist=gunner["rig"].pose.bones[side+"Hand"].head
            hand_error=max(hand_error,(wrist+Quaternion(UP,yaw)@Vector((.062,0,0))-
                                       rig["grips"][side].matrix_world.translation).length)
        for role in ("gunner","loader"):
            crew=rig[role]
            for side in SIDES:
                bones=crew["rig"].pose.bones
                foot=bones[side+"Foot"].head
                feet_error=max(feet_error,(foot-crew["feet"][side][0]).length)
                for start,end in (("Arm","ForeArm"),("ForeArm","Hand"),("UpLeg","Leg"),("Leg","Foot")):
                    posed=(bones[side+start].head-bones[side+end].head).length
                    rest=(crew["rest"][side+start]-crew["rest"][side+end]).length
                    limb_error=max(limb_error,abs(posed-rest))
    crouch=max(heights)-min(heights)
    assert crouch>.20,crouch
    assert shoulder_error<.012,shoulder_error
    assert hand_error<.012,hand_error
    assert feet_error<.001,feet_error
    assert limb_error<.012,limb_error
    return {"result":"PASS","frames_checked":END+1,"gunner_hip_drop_m":crouch,
            "maximum_shoulder_contact_error_m":shoulder_error,"maximum_grip_alignment_error_m":hand_error,
            "maximum_planted_foot_drift_m":feet_error,"maximum_limb_length_error_m":limb_error,
            "loader_hold":"crouched, hands on thighs"}


def build_animation():
    scene,root,rig=setup(ASSETS/"DShK_M1938_Fire02.blend")
    heights=[]
    for frame in range(0,END+1,2):
        scene.frame_set(frame)
        heights.append(pose_team(rig,frame).z)
    for role in ("gunner","loader"):
        linear_keys(rig[role]["rig"])
    record=verify(scene,rig,heights)
    scene.frame_set(0)
    add_cameras(scene)
    scene.render.resolution_x=1152
    scene.render.resolution_y=720
    scene.render.resolution_percentage=100
    scene.eevee.taa_render_samples=32
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(FIRING))
    for key,filename in (("base_glb_sha256",ASSETS/"DShK_M1938.glb"),("animated_scene_sha256",FIRING)):
        record[key]=hashlib.sha256(filename.read_bytes()).hexdigest()
    (REVIEW/"crew-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    print("Crew alignment checks passed",record,flush=True)
    return scene


def render(scene,view,frame,path):
    scene.frame_set(frame)
    scene.camera=bpy.data.objects[f"DShK {view} camera"]
    scene.render.filepath=str(path)
    bpy.ops.render.render(write_still=True)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--render-existing",action="store_true")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    if args.render_existing:
        bpy.ops.wm.open_mainfile(filepath=str(FIRING))
        scene=bpy.context.scene
        assert hashlib.sha256(FIRING.read_bytes()).hexdigest()==json.loads(
            (REVIEW/"crew-verification.json").read_text())["animated_scene_sha256"]
        FRAMES.mkdir(parents=True,exist_ok=True)
        scene.render.image_settings.file_format="JPEG"
        scene.render.image_settings.quality=97
        for frame in range(0,END,5):
            view="profile" if frame<420 else "opposite" if frame<610 else "context"
            render(scene,view,frame,FRAMES/f"frame-{frame//5:04d}.jpg")
            if frame%120==0:
                print(f"Review frame {frame//5+1}/192",flush=True)
    else:
        backup()
        export_static()
        scene=build_animation()
        scene.render.use_motion_blur=False
        scene.render.image_settings.file_format="PNG"
        for frame in SAMPLE_FRAMES:
            render(scene,"profile",frame,REVIEW/f"dshk-crew-profile-{frame:03d}.png")
        render(scene,"context",242,REVIEW/"dshk-crew-context.png")
        render(scene,"shoulder",242,REVIEW/"dshk-crew-shoulder.png")


if __name__=="__main__":
    main()
