"""Encode the rocket review, validate its media and refresh the Apache archive."""
import csv
import hashlib
import json
from pathlib import Path
import subprocess
import sys

import imageio_ffmpeg
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[1]
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/rocket-review-01"
FRAMES=ROOT/"Intermediate/ApacheRockets01"


def main():
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    font=ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf",19)
    views=(("close","ROCKETS | TUBE EXIT AND EXHAUST"),("tactical","ROCKETS | FLIGHT AND IMPACTS"))
    for view,title in views:
        files=sorted((FRAMES/view).glob("frame-*.png"))
        assert [p.name for p in files]==[f"frame-{i:04d}.png" for i in range(192)]
        video=REVIEW/f"apache-rockets-{view}.mp4"
        subprocess.run([ffmpeg,"-y","-v","error","-framerate","24","-i",str(FRAMES/view/"frame-%04d.png"),
            "-c:v","libx264","-crf","18","-pix_fmt","yuv420p","-movflags","+faststart",str(video)],check=True)
        subprocess.run([ffmpeg,"-v","error","-i",str(video),"-f","null","-"],check=True)
        frames=[]
        for i,path in enumerate(files[::2]):
            with Image.open(path) as src:im=src.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            draw=ImageDraw.Draw(im)
            draw.rectangle((0,0,768,34),fill=(12,21,27))
            draw.text((12,6),title,font=font,fill=(194,211,218))
            t=i/12
            phase="SETUP" if t<2 else "RIPPLE" if t<3.25 else "IMPACTS" if t<4.5 else "CLEARING" if t<6 else "HOVER"
            draw.text((642,6),phase,font=font,fill=(239,193,115) if 2<=t<4.5 else (160,182,192))
            frames.append(im)
        output=REVIEW/f"apache-rockets-{view}.gif"
        frames[0].save(output,save_all=True,append_images=frames[1:],duration=[80,80,90]*32,loop=0,optimize=True)
        with Image.open(output) as im:
            assert im.n_frames==96
            assert sum(im.seek(i) or im.info["duration"] for i in range(im.n_frames))==8000
    listing=FRAMES/"concat.txt"
    listing.write_text("\n".join(f"file '{(REVIEW/f'apache-rockets-{view}.mp4').as_posix()}'" for view,_ in views)+"\n",encoding="utf-8")
    combined=REVIEW/"apache-rockets-review.mp4"
    subprocess.run([ffmpeg,"-y","-v","error","-f","concat","-safe","0","-i",str(listing),
        "-c","copy","-movflags","+faststart",str(combined)],check=True)
    subprocess.run([ffmpeg,"-v","error","-i",str(combined),"-f","null","-"],check=True)
    has_detail=all((REVIEW/f"apache-rockets-detail-{frame:03d}.png").exists() for frame in (244,260))
    sheet=Image.new("RGB",(1536,1542 if has_detail else 1028),(12,21,27))
    draw=ImageDraw.Draw(sheet)
    for row,(view,_) in enumerate(views):
        for col,frame in enumerate((260,420)):
            with Image.open(REVIEW/f"apache-rockets-{view}-{frame:03d}.png") as src:
                im=src.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            x,y=col*768,row*514
            sheet.paste(im,(x,y+34))
            draw.text((x+14,y+6),f"{view.upper()} | {frame/120:.2f} SECONDS",font=font,fill=(194,211,218))
    if has_detail:
        for col,frame in enumerate((244,260)):
            with Image.open(REVIEW/f"apache-rockets-detail-{frame:03d}.png") as src:
                im=src.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            sheet.paste(im,(col*768,1062))
            draw.text((col*768+14,1034),f"TUBE EXIT / FINS | {frame/120:.2f} SECONDS",font=font,fill=(194,211,218))
    sheet.save(REVIEW/"apache-rockets-review-sheet.jpg",quality=94)
    path=REVIEW/"rocket-verification.json"
    info=json.loads(path.read_text(encoding="utf-8"))
    scene=ROOT/"SourceAssets/Riverfront/Apache/AH64_Apache_Rockets01.blend"
    assert info["animated_scene_sha256"]==hashlib.sha256(scene.read_bytes()).hexdigest()
    assert info["base_blend_sha256"]==hashlib.sha256((scene.parent/"AH64_Apache.blend").read_bytes()).hexdigest()
    info["media_checks"]={"result":"PASS","views":[v for v,_ in views],"frames_per_view":192,
        "video_fps":24,"duration_seconds_per_view":8,"combined_duration_seconds":16,
        "gif_frames_per_view":96,"gif_duration_ms":8000,"all_mp4_files_decode":True}
    path.write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    subprocess.run([sys.executable,str(ROOT/"Tools/package_riverfront_apache_review.py")],check=True,cwd=ROOT)
    archive=ROOT/"ReferenceArchive/Riverfront"
    with (archive/"manifest.csv").open(newline="",encoding="utf-8") as file:
        rows=[r for r in csv.DictReader(file) if r["category"]=="Apache"]
    for row in rows:
        data=(archive/row["archive_path"]).read_bytes()
        assert len(data)==int(row["bytes"])
        assert hashlib.sha256(data).hexdigest()==row["sha256"]
    print(f"Rocket videos, GIFs, scene hashes and {len(rows)} Apache media records verified.")


if __name__=="__main__":main()
