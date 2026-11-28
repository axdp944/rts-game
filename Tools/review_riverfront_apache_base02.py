"""Build/review the widened Apache bays and compact, squared engine nacelles."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import shutil

import bpy
from mathutils import Vector

import create_riverfront_apache as art
from apache_shell_revision import is_shell_part,refresh_current_shell

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
ARCHIVE=ROOT/"ReferenceArchive/Riverfront/Apache"
REVIEW=ARCHIVE/"base-model-review-02"
FRAMES=ROOT/"Intermediate/ApacheBase02TurntableFrames"
BACKUP=ASSETS/"Revisions/Base01"
REFERENCES=("98c442a3-7e6a-48a3-8b6b-921d8f07ddb6","1a4fdf0d-8e7f-49c8-93bc-cdbc3f2977ed",
            "9eff543a-9ec3-4913-a507-890517b4eba0")
VIEWS={"front":((20,0,5.0),8.2,(0,0,2.75)),
       "quarter":((12,-17,8),12.5,(.5,0,2.7)),
       "side":((0,-24,6),18.5,(-1.4,0,2.7)),
       "top":((0,0,25),18.5,(0,0,2.5)),
       "hero":((14,-20,10),21,(-1.5,0,2.45))}


def bounds(obj):
    root=bpy.data.objects.get("AH64_Apache_ART_ROOT")
    transform=root.matrix_world.inverted()@obj.matrix_world if root else obj.matrix_world
    points=[transform@Vector(v) for v in obj.bound_box]
    return [[min(v[i] for v in points) for i in range(3)],
            [max(v[i] for v in points) for i in range(3)]]


def shell_measurements():
    bpy.context.view_layer.update()
    engine=bounds(bpy.data.objects["Turboshaft nacelle 1"])
    fairing=bounds(bpy.data.objects["Avionics cheek 1"])
    return {"engine_bounds_m":engine,"engine_length_m":engine[1][0]-engine[0][0],
            "engine_width_m":engine[1][1]-engine[0][1],"fairing_outer_y_m":fairing[1][1]}


def render_view(scene,camera,name,version):
    location,scale,target=VIEWS[name]
    camera.location=location
    camera.data.ortho_scale=scale
    art.aim(camera,target)
    scene.camera=camera
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=64
    scene.render.use_motion_blur=False
    scene.render.resolution_x=1500
    scene.render.resolution_y=1000
    scene.render.resolution_percentage=100
    scene.render.filepath=str(REVIEW/f"apache-{version}-{name}.png")
    bpy.ops.render.render(write_still=True)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--turntable",action="store_true")
    parser.add_argument("--attachment-root",type=Path,default=Path.home()/"AppData/Local/Temp")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    BACKUP.mkdir(parents=True,exist_ok=True)
    for name in ("AH64_Apache.blend","AH64_Apache.glb","model-info.json"):
        if not (BACKUP/name).exists():
            shutil.copy2(ASSETS/name,BACKUP/name)
    refs=ARCHIVE/"supplied-references/base-corrections-02"
    refs.mkdir(parents=True,exist_ok=True)
    for i,uid in enumerate(REFERENCES,1):
        dest=refs/f"apache-correction-reference-{i:02d}.png"
        if not dest.exists():
            shutil.copy2(args.attachment_root/f"codex-clipboard-{uid}.png",dest)
    bpy.ops.wm.open_mainfile(filepath=str(BACKUP/"AH64_Apache.blend"))
    scene=bpy.context.scene
    before=shell_measurements()
    for view in ("front","quarter","side"):
        render_view(scene,scene.camera,view,"before")
    root,main_rotor,tail_rotor=art.build()
    root["apache_shell_revision"]=2
    scene,camera=art.studio()
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=64
    bpy.context.preferences.filepaths.save_version=0
    camera.location=VIEWS["hero"][0]
    camera.data.ortho_scale=VIEWS["hero"][1]
    art.aim(camera,VIEWS["hero"][2])
    bpy.ops.object.select_all(action="DESELECT")
    for obj in art.PARTS:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=root
    bpy.ops.export_scene.gltf(filepath=str(ASSETS/"AH64_Apache.glb"),use_selection=True,
        export_format="GLB",export_apply=True,export_animations=False,export_materials="EXPORT")
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache.blend"))
    after=shell_measurements()
    assert after["fairing_outer_y_m"]>before["fairing_outer_y_m"]*1.35
    assert after["engine_length_m"]<before["engine_length_m"]*.85
    assert after["engine_width_m"]>before["engine_width_m"]*1.15
    names=["MainRotor_PIVOT","TailRotor_PIVOT","ChinGun_PIVOT"]
    assert all(bpy.data.objects.get(name) for name in names)
    info={"shell_revision":2,"objects":len(art.PARTS),
        "mesh_triangles":sum(sum(len(p.vertices)-2 for p in o.data.polygons) for o in art.PARTS if o.type=="MESH"),
        "coordinates":"metres, +X nose, +Z up; GLB is Y-up","pivots":names,
        "status":"Revised flared avionics fairings and compact squared engines; standalone art."}
    (ASSETS/"model-info.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    record={"result":"PASS","before":before,"after":after,
        "checks":["fairings widened","nacelles shortened and widened","named animation pivots retained"],
        "base_blend_sha256":hashlib.sha256((ASSETS/"AH64_Apache.blend").read_bytes()).hexdigest(),
        "base_glb_sha256":hashlib.sha256((ASSETS/"AH64_Apache.glb").read_bytes()).hexdigest()}
    for view in VIEWS:
        render_view(scene,camera,view,"after")
    if args.turntable:
        FRAMES.mkdir(parents=True,exist_ok=True)
        scene.render.resolution_x=1152
        scene.render.resolution_y=768
        scene.eevee.taa_render_samples=32
        camera.data.ortho_scale=21
        for i in range(108):
            angle=-.95+i*math.tau/108
            camera.location=(-1.5+24*math.cos(angle),24*math.sin(angle),10)
            art.aim(camera,(-1.5,0,2.5))
            scene.render.filepath=str(FRAMES/f"frame-{i:04d}.png")
            bpy.ops.render.render(write_still=True)
            if i%18==0:
                print(f"Revised base turntable {i+1}/108",flush=True)
    # Carry only the changed static shell into a copy of the latest FX scene.
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun02.blend"))
    scene=bpy.context.scene
    scene.frame_set(0)
    replaced=refresh_current_shell()
    assert len([o for o in scene.objects if o.name.startswith("SpentCase.")])==13
    assert len([o for o in scene.objects if o.name.startswith("ReceiverSmoke.")])==26
    current=shell_measurements()
    assert abs(current["fairing_outer_y_m"]-after["fairing_outer_y_m"])<.001
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun03.blend"))
    record["animation_scene"]=str((ASSETS/"AH64_Apache_ChainGun03.blend").relative_to(ROOT)).replace("\\","/")
    record["animation_shell_parts"]=len(replaced)
    record["preserved_case_count"]=13
    record["preserved_smoke_count"]=26
    record["checks"].append("latest firing rig and receiver effects preserved with corrected shell")
    scene.frame_set(325)
    camera=bpy.data.objects["Case ejection context camera"]
    scene.camera=camera
    scene.render.filepath=str(REVIEW/"apache-updated-firing-scene.png")
    bpy.ops.render.render(write_still=True)
    (REVIEW/"base-revision-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    print("Base correction and animation compatibility checks passed",flush=True)


if __name__=="__main__":
    main()
