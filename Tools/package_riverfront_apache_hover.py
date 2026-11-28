"""Encode and archive the first rotor/hover animation review, with video QA."""

import hashlib
import json
from pathlib import Path
import subprocess
import sys

import imageio_ffmpeg
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/hover-review-01"
FRAMES=ROOT/"Intermediate/ApacheHoverReview01"


def main():
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    font=ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf",20)
    for view,title in (("close","APACHE | ROTORS AND HOVER"),("tactical","APACHE | TACTICAL CAMERA STUDY")):
        files=sorted((FRAMES/view).glob("frame-*.png"))
        assert len(files)==192, f"Expected 192 frames for {view}, got {len(files)}"
        assert [f.name for f in files]==[f"frame-{i:04d}.png" for i in range(192)]
        output=REVIEW/f"apache-hover-{view}.mp4"
        subprocess.run([ffmpeg,"-y","-v","error","-framerate","24","-i",str(FRAMES/view/"frame-%04d.png"),
                        "-c:v","libx264","-crf","19","-pix_fmt","yuv420p","-movflags","+faststart",str(output)],check=True)
        subprocess.run([ffmpeg,"-v","error","-i",str(output),"-f","null","-"],check=True)
        # Display-friendly 12 fps loop. Video preserves the full 24 fps motion.
        gif=[]
        for file in files[::2]:
            with Image.open(file) as src:
                image=src.convert("RGB").resize((768,512),Image.Resampling.LANCZOS)
            draw=ImageDraw.Draw(image)
            draw.rectangle((0,0,768,36),fill=(12,21,27))
            draw.text((16,7),title,font=font,fill=(194,211,218))
            gif.append(image)
        gif[0].save(REVIEW/f"apache-hover-{view}.gif",save_all=True,append_images=gif[1:],
                    duration=[80,80,90]*32,loop=0,optimize=True)
        with Image.open(REVIEW/f"apache-hover-{view}.gif") as im:
            assert im.n_frames==96
            assert sum(im.seek(i) or im.info["duration"] for i in range(im.n_frames))==8000
    # One convenient video: the same motion at both camera distances.
    listing=FRAMES/"concat.txt"
    listing.write_text("\n".join(f"file '{(REVIEW/f'apache-hover-{view}.mp4').as_posix()}'" for view in ("close","tactical"))+"\n",encoding="utf-8")
    subprocess.run([ffmpeg,"-y","-v","error","-f","concat","-safe","0","-i",str(listing),
                    "-c","copy","-movflags","+faststart",str(REVIEW/"apache-hover-review.mp4")],check=True)
    subprocess.run([ffmpeg,"-v","error","-i",str(REVIEW/"apache-hover-review.mp4"),"-f","null","-"],check=True)
    sheet=Image.new("RGB",(1536,1096),(12,21,27))
    for row,view in enumerate(("close","tactical")):
        for col,sec in enumerate((0,2)):
            with Image.open(REVIEW/f"apache-hover-{view}-{sec:02d}s.png") as image:
                image=image.convert("RGB").resize((768,512),Image.Resampling.LANCZOS)
            x,y=col*768,row*548
            sheet.paste(image,(x,y+36))
            ImageDraw.Draw(sheet).text((x+16,y+7),f"{view.upper()} | {sec} SECONDS",font=font,fill=(194,211,218))
    sheet.save(REVIEW/"apache-hover-review-sheet.jpg",quality=94)
    verification=json.loads((REVIEW/"animation-verification.json").read_text())
    verification["media_checks"]={"result":"PASS","frames_per_view":192,"video_fps":24,
        "gif_frames_per_view":96,"gif_duration_ms":8000,"all_mp4_files_decode":True}
    verification["animated_scene_sha256"]=hashlib.sha256((ROOT/"SourceAssets/Riverfront/Apache/AH64_Apache_Hover01.blend").read_bytes()).hexdigest()
    (REVIEW/"animation-verification.json").write_text(json.dumps(verification,indent=2)+"\n",encoding="utf-8")
    subprocess.run([sys.executable,str(ROOT/"Tools/package_riverfront_apache_review.py")],check=True,cwd=ROOT)
    print("Hover videos, GIFs, review sheet and archive manifest verified.")


if __name__=="__main__":
    main()
