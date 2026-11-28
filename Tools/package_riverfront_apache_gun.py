"""Package the standalone chain-gun review and refresh archived media records."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

import imageio_ffmpeg
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/chain-gun-review-01"
FRAMES=ROOT/"Intermediate/ApacheGunReview01"


def main():
    global REVIEW,FRAMES
    parser=argparse.ArgumentParser()
    parser.add_argument("--revision",choices=("01","02"),default="01")
    args=parser.parse_args()
    if args.revision=="02":
        REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/chain-gun-review-02"
        FRAMES=ROOT/"Intermediate/ApacheGunReview02"
        views=(("detail","BRASS EJECTION | GUN DETAIL"),("context","BRASS AND GREY RECEIVER SMOKE"),
               ("slow-detail","BRASS EJECTION | QUARTER SPEED"))
        poses=(285,325)
        record="ejection-verification.json"
    else:
        views=(("close","CHAIN GUN | AIM AND RECOIL"),("tactical","CHAIN GUN | BURST AND IMPACTS"))
        poses=(240,285)
        record="gun-animation-verification.json"
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    font=ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf",19)
    for view,title in views:
        files=sorted((FRAMES/view).glob("frame-*.png"))
        count=144 if view=="slow-detail" else 192
        assert [f.name for f in files]==[f"frame-{i:04d}.png" for i in range(count)]
        output=REVIEW/f"apache-gun-{view}.mp4"
        subprocess.run([ffmpeg,"-y","-v","error","-framerate","24","-i",str(FRAMES/view/"frame-%04d.png"),
                        "-c:v","libx264","-crf","18","-pix_fmt","yuv420p","-movflags","+faststart",str(output)],check=True)
        subprocess.run([ffmpeg,"-v","error","-i",str(output),"-f","null","-"],check=True)
        gif=[]
        for index,file in enumerate(files[::2]):
            with Image.open(file) as src:
                image=src.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            draw=ImageDraw.Draw(image)
            draw.rectangle((0,0,768,34),fill=(12,21,27))
            draw.text((14,6),title,font=font,fill=(194,211,218))
            t=2+index/48 if view=="slow-detail" else index/12
            phase="ACQUIRING" if t<2 else "BURST" if t<3.2 else "CEASE FIRE" if t<4.7 else "RETURN TO REST"
            draw.text((553,6),phase,font=font,fill=(239,193,115) if phase=="BURST" else (160,182,192))
            gif.append(image)
        gif[0].save(REVIEW/f"apache-gun-{view}.gif",save_all=True,append_images=gif[1:],
                    duration=[80,80,90]*(count//6),loop=0,optimize=True)
        with Image.open(REVIEW/f"apache-gun-{view}.gif") as image:
            assert image.n_frames==count//2
            assert sum(image.seek(i) or image.info["duration"] for i in range(image.n_frames))==count/24*1000
    listing=FRAMES/"concat.txt"
    listing.write_text("\n".join(f"file '{(REVIEW/f'apache-gun-{view}.mp4').as_posix()}'" for view,_ in views)+"\n",encoding="utf-8")
    combined=REVIEW/"apache-chain-gun-review.mp4"
    subprocess.run([ffmpeg,"-y","-v","error","-f","concat","-safe","0","-i",str(listing),
                    "-c","copy","-movflags","+faststart",str(combined)],check=True)
    subprocess.run([ffmpeg,"-v","error","-i",str(combined),"-f","null","-"],check=True)
    sheet=Image.new("RGB",(1536,1028),(12,21,27))
    for row,(view,_) in enumerate(views[:2]):
        for col,frame in enumerate(poses):
            with Image.open(REVIEW/f"apache-gun-{view}-{frame:03d}.png") as image:
                image=image.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            x,y=col*768,row*514
            sheet.paste(image,(x,y+34))
            ImageDraw.Draw(sheet).text((x+14,y+6),f"{view.upper()} | {frame/120:.2f} SECONDS",font=font,fill=(194,211,218))
    sheet.save(REVIEW/"apache-gun-review-sheet.jpg",quality=94)
    path=REVIEW/record
    info=json.loads(path.read_text())
    info["media_checks"]={"result":"PASS","frames_per_view":192,"video_fps":24,
        "gif_frames_per_view":96,"gif_duration_ms":8000,"all_mp4_files_decode":True}
    if args.revision=="02":
        info["media_checks"]["quarter_speed_detail"]={"source_time_seconds":[2,3.5],"frames":144,
            "output_seconds":6,"gif_frames":72,"gif_duration_ms":6000,"shutter_seconds":1/192}
    info["animated_scene_sha256"]=hashlib.sha256((ROOT/f"SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun{args.revision}.blend").read_bytes()).hexdigest()
    path.write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    subprocess.run([sys.executable,str(ROOT/"Tools/package_riverfront_apache_review.py")],check=True,cwd=ROOT)
    print("Chain-gun videos, GIFs, review sheet, and manifest verified.")


if __name__=="__main__":
    main()
