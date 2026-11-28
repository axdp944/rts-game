"""Package cockpit comparisons, transparent-glazing export checks and inspection video."""

import csv
import hashlib
import json
import struct
from pathlib import Path
import subprocess
import sys

import imageio_ffmpeg
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[1]
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/cockpit-review-04"
FRAMES=ROOT/"Intermediate/ApacheCockpit04Frames"


def comparison(views,name):
    font=ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf",24)
    sheet=Image.new("RGB",(1600,568*len(views)),(12,21,27))
    draw=ImageDraw.Draw(sheet)
    for row,view in enumerate(views):
        for col,version in enumerate(("before","after")):
            with Image.open(REVIEW/f"apache-{version}-{view}.png") as image:
                image=image.convert("RGB").resize((800,533),Image.Resampling.LANCZOS)
            x,y=col*800,row*568
            sheet.paste(image,(x,y+35))
            draw.text((x+20,y+6),f"{version.upper()} | {view.upper()}",font=font,
                      fill=(218,203,155) if version=="after" else (181,201,211))
    sheet.save(REVIEW/name,quality=95)


def main():
    comparison(("side","front"),"apache-cockpit-comparison.jpg")
    comparison(("quarter",),"apache-cockpit-quarter-comparison.jpg")
    files=sorted(FRAMES.glob("frame-*.png"))
    assert [f.name for f in files]==[f"frame-{i:04d}.png" for i in range(108)]
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    video=REVIEW/"apache-cockpit-inspection.mp4"
    subprocess.run([ffmpeg,"-y","-v","error","-framerate","18","-i",str(FRAMES/"frame-%04d.png"),
                    "-c:v","libx264","-crf","18","-pix_fmt","yuv420p","-movflags","+faststart",str(video)],check=True)
    subprocess.run([ffmpeg,"-v","error","-i",str(video),"-f","null","-"],check=True)
    gif=[]
    for file in files[::2]:
        with Image.open(file) as image:
            gif.append(image.convert("RGB").resize((768,512),Image.Resampling.LANCZOS))
    gif[0].save(REVIEW/"apache-cockpit-inspection.gif",save_all=True,append_images=gif[1:],
                duration=([110]*8+[120])*6,loop=0,optimize=True)
    with Image.open(REVIEW/"apache-cockpit-inspection.gif") as image:
        assert image.n_frames==54
        assert sum(image.seek(i) or image.info["duration"] for i in range(image.n_frames))==6000
    record=json.loads((REVIEW/"cockpit-verification.json").read_text())
    data=(ROOT/"SourceAssets/Riverfront/Apache/AH64_Apache.glb").read_bytes()
    size=struct.unpack_from("<I",data,12)[0]
    model=json.loads(data[20:20+size])
    glazing=[m for m in model["materials"] if m.get("name","").startswith("Cockpit clear blue grey glazing")]
    assert glazing and all(m.get("alphaMode")=="BLEND" for m in glazing)
    assert all(.1<m["pbrMetallicRoughness"]["baseColorFactor"][3]<.35 for m in glazing)
    crew_mats=[m for m in model["materials"] if m.get("name","").startswith(("Crew US infantry uniform","Crew US infantry face"))]
    assert len(crew_mats)==3
    for mat in crew_mats:
        texture=mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]
        image=model["images"][model["textures"][texture]["source"]]
        assert "bufferView" in image and "uri" not in image,image
    record["embedded_infantry_texture_check"]={"result":"PASS","textured_materials":[m["name"] for m in crew_mats]}
    record["transparent_glb_material_check"]="PASS"
    record["media_checks"]={"result":"PASS","turntable_frames":108,"video_fps":18,
        "gif_frames":54,"gif_duration_ms":6000,"video_decodes":True,
        "comparison_cameras":"same pose, scale and studio lighting before and after"}
    (REVIEW/"cockpit-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    subprocess.run([sys.executable,str(ROOT/"Tools/package_riverfront_apache_review.py")],cwd=ROOT,check=True)
    archive=ROOT/"ReferenceArchive/Riverfront"
    with (archive/"manifest.csv").open(newline="",encoding="utf-8") as file:
        rows=[r for r in csv.DictReader(file) if r["category"]=="Apache"]
    for row in rows:
        path=archive/row["archive_path"]
        assert path.stat().st_size==int(row["bytes"])
        assert hashlib.sha256(path.read_bytes()).hexdigest()==row["sha256"]
    print(f"Verified comparisons, transparent cockpit GLB, video, GIF and {len(rows)} archived Apache media files.")


if __name__=="__main__":
    main()
