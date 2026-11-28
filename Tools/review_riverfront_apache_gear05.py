"""Review rearward-raked Apache main gear and preserve the established FX rig."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import shutil

import bpy
from mathutils import Vector

import create_riverfront_apache as art
from apache_shell_revision import refresh_current_shell
from review_riverfront_apache_cockpit04 import rig_snapshot,verify as verify_cockpit

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/landing-gear-review-05"
BACKUP=ASSETS/"Revisions/Base04"
FRAMES=ROOT/"Intermediate/ApacheGear05Frames"
VIEWS={"side":((1.6,-20,2.0),7.3,(1.6,0,2.0)),
       "front":((20,0,2.0),7.5,(.8,0,2.0)),
       "quarter":((10,-14,5.6),9.5,(1.2,0,2.0)),
       "gear-detail":((5,-12,3.4),5.0,(1.30,0,1.05)),
       "hero":((14,-20,10),21,(-1.5,0,2.45))}


def render(scene,camera,view,version):
    camera.location,scale,target=VIEWS[view]
    camera.data.ortho_scale=scale
    art.aim(camera,target)
    scene.camera=camera
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=64
    scene.render.use_motion_blur=False
    scene.render.resolution_x=1500
    scene.render.resolution_y=1000
    scene.render.resolution_percentage=100
    scene.render.filepath=str(REVIEW/f"apache-{version}-{view}.png")
    bpy.ops.render.render(write_still=True)


def endpoints(obj):
    # The actual generated cylinder's local Z axis gives its manufactured centerline.
    zs=[v.co.z for v in obj.data.vertices]
    transform=bpy.data.objects["AH64_Apache_ART_ROOT"].matrix_world.inverted()@obj.matrix_world
    return [transform@Vector((0,0,z)) for z in (min(zs),max(zs))]


def verify_gear():
    bpy.context.view_layer.update()
    result=[]
    for side in (-1,1):
        arm=bpy.data.objects[f"Main gear trailing arm {side}"]
        pivot,axle=endpoints(arm)
        upper,collar=endpoints(bpy.data.objects[f"Main gear upper shock {side}"])
        _,lower=endpoints(bpy.data.objects[f"Main gear chrome piston {side}"])
        wheel=bpy.data.objects[f"Main landing wheel {side} tire"]
        transform=bpy.data.objects["AH64_Apache_ART_ROOT"].matrix_world.inverted()@wheel.matrix_world
        axis=(transform.to_3x3()@Vector((0,0,1))).normalized()
        assert axle.x<pivot.x-1.0,(pivot,axle)
        assert axle.z<pivot.z-.8
        assert abs(axle.y)>abs(pivot.y)+.5
        assert abs(upper.y)<abs(lower.y)-.4
        assert abs(axis.dot(Vector((0,1,0))))>.99999,axis
        assert abs(wheel.location.x-axle.x)<.001
        # The strut joins the trailing arm rather than floating beside it.
        direction=axle-pivot
        t=(lower-pivot).dot(direction)/direction.length_squared
        assert .5<t<1.0
        assert (lower-(pivot+t*direction)).length<.00001
        result.append({"side":side,"forward_pivot_m":list(pivot),"axle_m":list(axle),
            "shock_upper_m":list(upper),"shock_lower_m":list(lower),
            "rearward_displacement_m":pivot.x-axle.x,
            "side_rake_from_vertical_deg":math.degrees(math.atan2(pivot.x-axle.x,pivot.z-axle.z)),
            "wheel_axis":list(axis),"shock_arm_join_fraction":t})
    assert abs(result[0]["axle_m"][1]+result[1]["axle_m"][1])<.00001
    assert not any(o.name.startswith("Trailing gear brace") for o in bpy.context.scene.objects)
    return {"result":"PASS","main_gear":result,
        "checks":["wheels aft of forward fuselage pivots","arms slope down and rearward",
                  "outward main gear splay","upper shock mounts inboard of lower joints",
                  "struts meet the arms","vertical wheel planes","left/right symmetry"]}


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--turntable",action="store_true")
    parser.add_argument("--samples",action="store_true",help="Render initial views without replacing deliverables")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    BACKUP.mkdir(parents=True,exist_ok=True)
    for name in ("AH64_Apache.blend","AH64_Apache.glb","model-info.json"):
        if not (BACKUP/name).exists():shutil.copy2(ASSETS/name,BACKUP/name)
    if not args.samples:
        bpy.ops.wm.open_mainfile(filepath=str(BACKUP/"AH64_Apache.blend"))
        for view in ("side","front","quarter"):
            render(bpy.context.scene,bpy.context.scene.camera,view,"before")
    root,_,_=art.build()
    root["apache_shell_revision"]=5
    scene,camera=art.studio()
    record=verify_gear()
    record["cockpit_regression"]=verify_cockpit(scene)
    if args.samples:
        for view in ("side","front","gear-detail"):
            render(scene,camera,view,"sample")
        print("Gear samples and geometry checks passed",flush=True)
        return
    camera.location,scale,target=VIEWS["quarter"]
    camera.data.ortho_scale=scale
    art.aim(camera,target)
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=64
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action="DESELECT")
    for obj in art.PARTS:obj.select_set(True)
    bpy.context.view_layer.objects.active=root
    bpy.ops.export_scene.gltf(filepath=str(ASSETS/"AH64_Apache.glb"),use_selection=True,
        export_format="GLB",export_apply=True,export_animations=False,export_materials="EXPORT")
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache.blend"))
    info={"shell_revision":5,"crew_count":2,"side_windows_per_side":2,"objects":len(art.PARTS),
        "mesh_triangles":sum(sum(len(p.vertices)-2 for p in o.data.polygons) for o in art.PARTS if o.type=="MESH"),
        "coordinates":"metres, +X nose, +Z up; GLB Y-up",
        "status":"Rearward-raked main gear with outboard wheels and inboard shock mounts; cockpit and crew retained."}
    (ASSETS/"model-info.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    for view in VIEWS:render(scene,camera,view,"after")
    if args.turntable:
        FRAMES.mkdir(parents=True,exist_ok=True)
        scene.render.resolution_x=1152
        scene.render.resolution_y=768
        scene.eevee.taa_render_samples=48
        camera.data.ortho_scale=10.5
        for i in range(108):
            angle=-math.pi/2+math.tau*i/108
            camera.location=(1.1+17*math.cos(angle),17*math.sin(angle),4.2)
            art.aim(camera,(1.1,0,1.8))
            scene.render.filepath=str(FRAMES/f"frame-{i:04d}.png")
            bpy.ops.render.render(write_still=True)
            if i%18==0:print(f"Gear inspection {i+1}/108",flush=True)
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun05.blend"))
    scene=bpy.context.scene
    before=rig_snapshot(scene)
    refresh_current_shell()
    after=rig_snapshot(scene)
    difference=max(abs(a-b) for key in before for a,b in zip(before[key],after[key]))
    assert difference<.00001,difference
    record["rig_transform_audit"]={"result":"PASS","sampled_frames":[0,240,325,960],"maximum_matrix_or_color_difference":difference}
    record["animation_gear_check"]=verify_gear()
    assert len([o for o in scene.objects if o.name.startswith("Main landing wheel") and o.name.endswith(" tire")])==2
    assert len([o for o in scene.objects if o.name.startswith("SpentCase.")])==13
    assert len([o for o in scene.objects if o.name.startswith("ReceiverSmoke.")])==26
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun06.blend"))
    scene.frame_set(325)
    scene.camera=bpy.data.objects["Case ejection context camera"]
    scene.render.filepath=str(REVIEW/"apache-gear-firing-scene.png")
    bpy.ops.render.render(write_still=True)
    record["firing_scene"]="SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun06.blend"
    record["preserved_case_count"]=13
    record["preserved_smoke_count"]=26
    for ext in ("glb","blend"):
        record[f"base_{ext}_sha256"]=hashlib.sha256((ASSETS/f"AH64_Apache.{ext}").read_bytes()).hexdigest()
    (REVIEW/"gear-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    print("Gear geometry, cockpit and firing rig checks passed",flush=True)


if __name__=="__main__":main()
