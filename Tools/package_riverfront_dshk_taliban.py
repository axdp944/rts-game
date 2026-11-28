"""Package and archive the DShK crew alignment review."""
import json
import shutil
import struct
import subprocess

import imageio_ffmpeg
from PIL import Image,ImageDraw,ImageFont

from package_riverfront_dshk import ASSETS,CATEGORY,ROOT,archive,fingerprint

REVIEW=CATEGORY/"review-03"
FRAMES=ROOT/"Intermediate/DShKReview03"
FONT="C:/Windows/Fonts/bahnschrift.ttf"


def verify_glb():
    filename=ASSETS/"DShK_M1938.glb"
    data=filename.read_bytes()
    assert struct.unpack_from("<4sII",data)==(b"glTF",2,len(data))
    length=struct.unpack_from("<I",data,12)[0]
    model=json.loads(data[20:20+length])
    names={node.get("name","") for node in model["nodes"]}
    for required in ("DShK_M1938_ART_ROOT","DShK_ELEVATION","DShK_RECOIL_SLIDE",
                     "Crew gunner turban wardrobe posed static export",
                     "Crew loader pakol wardrobe posed static export"):
        assert required in names,required
    assert not model.get("skins") and not model.get("animations")
    assert not any(name.startswith("STUDIO") for name in names)
    assert all("bufferView" in image for image in model["images"])
    assert len(model["images"])==4
    return {"result":"PASS","embedded_wardrobe_textures":len(model["images"])}


def comparison():
    result=Image.new("RGB",(1600,535),(14,23,30))
    draw=ImageDraw.Draw(result)
    font=ImageFont.truetype(FONT,22)
    for column,(frame,label) in enumerate(((0,"READY POSE"),(242,"ELEVATED  /  CROUCH"))):
        with Image.open(REVIEW/f"dshk-crew-profile-{frame:03d}.png") as source:
            result.paste(source.convert("RGB").resize((800,500),Image.Resampling.LANCZOS),(column*800,35))
        draw.text((column*800+14,5),label,font=font,fill=(218,216,201))
    result.save(REVIEW/"dshk-crew-crouch-comparison.jpg",quality=95)


def main():
    path=REVIEW/"crew-verification.json"
    record=json.loads(path.read_text(encoding="utf-8"))
    assert record["animated_scene_sha256"]==fingerprint(ASSETS/"DShK_M1938_Fire03.blend")["sha256"]
    assert record["base_glb_sha256"]==fingerprint(ASSETS/"DShK_M1938.glb")["sha256"]
    record["static_export"]=verify_glb()
    frames=sorted(FRAMES.glob("frame-*.jpg"))
    assert [file.name for file in frames]==[f"frame-{i:04d}.jpg" for i in range(192)]
    for frame in frames:
        with Image.open(frame) as image:
            image.load()
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    output=REVIEW/"dshk-crew-review.mp4"
    subprocess.run([ffmpeg,"-y","-v","error","-xerror","-framerate","24","-i",str(FRAMES/"frame-%04d.jpg"),
                    "-c:v","libx264","-crf","18","-pix_fmt","yuv420p","-movflags","+faststart",str(output)],check=True)
    subprocess.run([ffmpeg,"-v","error","-xerror","-i",str(output),"-f","null","-"],check=True)
    comparison()
    asset_inputs=ASSETS/"Inputs/TalibanCrew"
    archived_maps=CATEGORY/"source-research/taliban-crew-inputs"
    archived_maps.mkdir(parents=True,exist_ok=True)
    for file in asset_inputs.glob("*.jpg"):
        shutil.copy2(file,archived_maps/file.name)
    provenance={"character_source":fingerprint(ROOT/"Tools/review_riverfront_taliban_infantry.py"),
                "exporter":fingerprint(ROOT/"Tools/export_riverfront_taliban_crew.py"),
                "inputs":[fingerprint(file) for file in sorted(asset_inputs.iterdir())],
                "credit":"Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT, with Riverfront wardrobe and surface art."}
    (ASSETS/"source-provenance.json").write_text(json.dumps(provenance,indent=2)+"\n",encoding="utf-8")
    details=json.loads((ASSETS/"Revisions/SecondPass02/model-info.json").read_text(encoding="utf-8"))
    details.update(revision=3,crew=["Slate turban gunner","Woodland pakol loader"],static_export=record["static_export"])
    (ASSETS/"model-info.json").write_text(json.dumps(details,indent=2)+"\n",encoding="utf-8")
    record["media_checks"]={"result":"PASS","video_frames":192,"fps":24,"duration_seconds":8}
    path.write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    count=archive()
    print(f"Verified current GLB, firing video and {count} archived DShK media records.")


if __name__=="__main__":
    main()
