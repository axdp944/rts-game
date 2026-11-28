"""Unobstructed static weapon review, without changing the editable asset."""
import argparse
from pathlib import Path
import bpy
from animate_riverfront_apache import aim

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/DShK-M1938"
REVIEW=ROOT/"ReferenceArchive/Riverfront/DShK-M1938/review-02"
VIEWS={"quarter":(2.9,-4.6,2.5),"side":(0,-6,1.5)}


def render(source,views):
    bpy.ops.wm.open_mainfile(filepath=str(source))
    scene=bpy.context.scene
    for obj in scene.objects:
        if obj.type=="MESH" and obj.name.startswith("Crew "):
            obj.hide_render=True
    scene.render.resolution_x=1500
    scene.render.resolution_y=1100
    scene.render.resolution_percentage=100
    scene.render.use_motion_blur=False
    scene.eevee.taa_render_samples=96
    camera=bpy.data.objects["DShK context camera"]
    scene.camera=camera
    for view,output in views:
        camera.location=VIEWS[view]
        camera.data.ortho_scale=3.65
        aim(camera,(.05,-.10,1.08))
        scene.render.filepath=str(REVIEW/output)
        bpy.ops.render.render(write_still=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--compare",action="store_true")
    args=parser.parse_args()
    render(ASSETS/"DShK_M1938.blend",[(name,f"dshk-weapon-only-{name}.png") for name in VIEWS])
    if args.compare:
        render(ASSETS/"Revisions/FirstPass01/DShK_M1938.blend",[("side","dshk-baseline-matched-side.png")])
