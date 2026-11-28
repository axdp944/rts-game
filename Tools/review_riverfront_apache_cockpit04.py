"""Review the two-pane transparent Apache cockpit and tandem crew revision."""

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

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
ARCHIVE=ROOT/"ReferenceArchive/Riverfront/Apache"
REVIEW=ARCHIVE/"cockpit-review-04"
BACKUP=ASSETS/"Revisions/Base03"
FRAMES=ROOT/"Intermediate/ApacheCockpit04Frames"
SOURCES=("7a07a062-b492-4cc0-b315-9661105c13f0","8cb762c0-baef-4e01-ab1a-3245b46ddf6a",
         "40796fe2-d81b-4937-8488-36a9e3c588cd","b79b12ed-9dbe-4888-8fb3-476b20021e00",
         "52c226a9-6a5d-492a-964a-03f8e30e6d40")
VIEWS={"side":((2,-18,5.0),5.6,(2.0,0,3.08)),
       "front":((15,-.3,5.2),5.0,(1.9,0,3.0)),
       "quarter":((10,-13,6.8),6.8,(2,0,3.02)),
       "other-side":((2,18,5.0),5.6,(2,0,3.08)),
       "hero":((14,-20,10),21,(-1.5,0,2.45))}
RIG_NAMES=("FlightMotion_ROOT","MainRotor_PIVOT","TailRotor_PIVOT","ChinGun_PIVOT",
           "GunRecoil_SLIDE","ChainGun_MUZZLE","ChainGun_CASE_EJECT","SpentCase.00","ReceiverSmoke.00.-1")


def rig_snapshot(scene):
    result={}
    for frame in (0,240,325,960):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        for name in RIG_NAMES:
            obj=bpy.data.objects[name]
            result[(frame,name)]=tuple(v for row in obj.matrix_world for v in row)+tuple(obj.color)
    scene.frame_set(0)
    return result


def render(scene,camera,view,version):
    location,scale,target=VIEWS[view]
    camera.location=location
    camera.data.ortho_scale=scale
    art.aim(camera,target)
    scene.camera=camera
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=96
    scene.render.use_motion_blur=False
    scene.render.resolution_x=1500
    scene.render.resolution_y=1000
    scene.render.resolution_percentage=100
    scene.render.filepath=str(REVIEW/f"apache-{version}-{view}.png")
    bpy.ops.render.render(write_still=True)


def first_opaque_to_helmet(scene,helmet):
    origin=Vector((2,-18,5))
    direction=(helmet.matrix_world @ (sum((Vector(v) for v in helmet.bound_box),Vector())/8)-origin).normalized()
    deps=bpy.context.evaluated_depsgraph_get()
    for _ in range(20):
        hit,point,normal,index,obj,matrix=scene.ray_cast(deps,origin,direction,distance=30)
        if not hit:
            return None
        if obj.name.startswith("Cockpit") and "glazing" in obj.name:
            origin=point+direction*.001
            continue
        return obj.name
    return None


def verify(scene):
    bpy.context.view_layer.update()
    counts={str(side):len([o for o in scene.objects if o.name.startswith(f"Cockpit side glazing {side} ")]) for side in (-1,1)}
    assert counts=={"-1":2,"1":2},counts
    assert not bpy.data.objects.get("Stepped tandem cockpit shell")
    helmets=[bpy.data.objects[f"Crew {role} flight helmet"] for role in ("rear pilot","front crew")]
    assert max(v.co.z for v in helmets[0].data.vertices)>max(v.co.z for v in helmets[1].data.vertices)+.3
    sightlines={h.name:first_opaque_to_helmet(scene,h) for h in helmets}
    assert all(name and name.startswith("Crew ") for name in sightlines.values()),sightlines
    upper=bpy.data.objects["Cockpit forward glazing 1"]
    edge=(Vector(upper.data.vertices[2].co)+Vector(upper.data.vertices[3].co))/2
    beams=[o for o in scene.objects if o.name.startswith("Canopy roof frame")]
    gap=min((o.matrix_world.translation-edge).length for o in beams)
    assert gap<.00001,gap
    alpha=upper.data.materials[0].node_tree.nodes.get("Principled BSDF").inputs["Alpha"].default_value
    assert .1<alpha<.35
    bodies=[bpy.data.objects[f"Crew {role} US infantry body"] for role in ("rear pilot","front crew")]
    assert abs(bodies[0].location.z-2.62)<.0001
    assert abs(bodies[1].location.z-2.25)<.0001
    assert all("SK_USInfantry.glb" in obj["source_asset"] for obj in bodies)
    assert not any(o.type=="ARMATURE" for o in scene.objects)
    # A horizontal side sightline below mid-torso must stop at the painted sill.
    deps=bpy.context.evaluated_depsgraph_get()
    hit,_,_,_,sill,_=scene.ray_cast(deps,Vector((1.05,-4,2.76)),Vector((0,1,0)),distance=4)
    assert hit and sill.name.startswith("Cockpit lower sill"),sill.name if hit else None
    outline=bpy.data.objects["Cockpit side glazing -1 front"]
    points=[v.co for v in outline.data.vertices[:7]]
    slope_a=(points[5].z-points[6].z)/(points[5].x-points[6].x)
    slope_b=(points[4].z-points[5].z)/(points[4].x-points[5].x)
    assert abs(slope_a-slope_b)>.2,(slope_a,slope_b)
    stack=bpy.data.objects["Cabin rear instrument pedestal"]
    assert stack.dimensions.x>=.79 and stack.dimensions.z>=.75
    return {"result":"PASS","side_window_counts":counts,"visible_crew":sightlines,
            "crew_source":"Tools/RiverfrontUSInfantryArt.zip; posed body and Face primitives; original texture maps",
            "crew_hip_heights_m":[obj.location.z for obj in bodies],
            "rear_lower_torso_occluder":sill.name,"front_lower_edge_slopes":[slope_a,slope_b],
            "rear_instrument_pedestal_dimensions_m":list(stack.dimensions),
            "rear_helmet_height_m":max(v.co.z for v in helmets[0].data.vertices),"front_helmet_height_m":max(v.co.z for v in helmets[1].data.vertices),
            "upper_windshield_to_frame_midpoint_gap_m":gap,"glazing_alpha":alpha,
            "checks":["two side panes on each side","upper front glass reaches frame",
                      "two helmet sightlines reach crew through glazing","rear crew position higher than front",
                      "thin tinted transparent glass","opaque canopy filler removed"]}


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
    refs=ARCHIVE/"supplied-references/cockpit-corrections-03"
    refs.mkdir(parents=True,exist_ok=True)
    for i,uid in enumerate(SOURCES,1):
        dest=refs/f"apache-cockpit-reference-{i:02d}.png"
        if not dest.exists():
            shutil.copy2(args.attachment_root/f"codex-clipboard-{uid}.png",dest)
    bpy.ops.wm.open_mainfile(filepath=str(BACKUP/"AH64_Apache.blend"))
    scene=bpy.context.scene
    for view in ("side","front","quarter"):
        render(scene,scene.camera,view,"before")
    root,_,_=art.build()
    root["apache_shell_revision"]=4
    scene,camera=art.studio()
    scene.render.engine="BLENDER_EEVEE"
    scene.eevee.taa_render_samples=96
    camera.location=VIEWS["quarter"][0]
    camera.data.ortho_scale=VIEWS["quarter"][1]
    art.aim(camera,VIEWS["quarter"][2])
    record=verify(scene)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.object.select_all(action="DESELECT")
    for obj in art.PARTS:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=root
    bpy.ops.export_scene.gltf(filepath=str(ASSETS/"AH64_Apache.glb"),use_selection=True,
        export_format="GLB",export_apply=True,export_animations=False,export_materials="EXPORT")
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache.blend"))
    info={"shell_revision":4,"crew_count":2,"side_windows_per_side":2,"objects":len(art.PARTS),
        "mesh_triangles":sum(sum(len(p.vertices)-2 for p in o.data.polygons) for o in art.PARTS if o.type=="MESH"),
        "coordinates":"metres, +X nose, +Z up; GLB Y-up",
        "status":"Lowered US infantry crew, deep instrument stack and angled front side sill; flared fairings and revised engines retained."}
    (ASSETS/"model-info.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    for view in VIEWS:
        render(scene,camera,view,"after")
    if args.turntable:
        FRAMES.mkdir(parents=True,exist_ok=True)
        scene.render.resolution_x=1152
        scene.render.resolution_y=768
        scene.eevee.taa_render_samples=64
        camera.data.ortho_scale=7.8
        for i in range(108):
            a=-1.30*math.cos(i*math.tau/108)
            camera.location=(2+14*math.cos(a),14*math.sin(a),6.8)
            art.aim(camera,(2,0,3.02))
            scene.render.filepath=str(FRAMES/f"frame-{i:04d}.png")
            bpy.ops.render.render(write_still=True)
            if i%18==0:
                print(f"Cockpit inspection {i+1}/108",flush=True)
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun04.blend"))
    scene=bpy.context.scene
    before_rig=rig_snapshot(scene)
    refresh_current_shell()
    after_rig=rig_snapshot(scene)
    difference=max(abs(x-y) for key in before_rig for x,y in zip(before_rig[key],after_rig[key]))
    assert difference<.00001,difference
    record["rig_transform_audit"]={"result":"PASS","sampled_frames":[0,240,325,960],
        "maximum_matrix_or_color_difference":difference}
    assert len([o for o in scene.objects if o.name.startswith("Cockpit side glazing ")])==4
    assert len([o for o in scene.objects if o.name.startswith("SpentCase.")])==13
    assert len([o for o in scene.objects if o.name.startswith("ReceiverSmoke.")])==26
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/"AH64_Apache_ChainGun05.blend"))
    scene.frame_set(325)
    scene.camera=bpy.data.objects["Case ejection context camera"]
    scene.render.filepath=str(REVIEW/"apache-cockpit-firing-scene.png")
    bpy.ops.render.render(write_still=True)
    record["firing_scene"]="SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun05.blend"
    record["preserved_case_count"]=13
    record["preserved_smoke_count"]=26
    record["base_glb_sha256"]=hashlib.sha256((ASSETS/"AH64_Apache.glb").read_bytes()).hexdigest()
    record["base_blend_sha256"]=hashlib.sha256((ASSETS/"AH64_Apache.blend").read_bytes()).hexdigest()
    (REVIEW/"cockpit-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    print("Cockpit geometry, crew visibility and rig compatibility checks passed",flush=True)


if __name__=="__main__":
    main()
