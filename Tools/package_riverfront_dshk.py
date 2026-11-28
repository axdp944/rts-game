"""Package DShK studio/animation reviews and preserve the shared media manifest."""
import csv
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from zipfile import ZipFile

import imageio_ffmpeg
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[1]
ARCHIVE=ROOT/"ReferenceArchive/Riverfront"
CATEGORY=ARCHIVE/"DShK-M1938"
REVIEW=CATEGORY/"review-02"
FRAMES=ROOT/"Intermediate/DShKReview02"
ASSETS=ROOT/"SourceAssets/Riverfront/DShK-M1938"
IDS=("c48fc22f-f78f-44ac-bc04-6ef2ad596256","07515d11-0803-4291-ac9d-5be919de16da",
     "0a3392d5-59e0-46d0-b5df-a617f8fb62a1","d7820e04-2923-4c47-929b-72069adf305a",
     "4750a0a3-dc8b-4ce4-a108-60fae13989dd","d5ab4582-183f-49e5-a319-9b640a0ad60e",
     "3857838e-3660-4459-b2bb-a82c6e11ad0e","b07ceef4-2794-4a68-ac31-cbf1e0dab580",
     "7b6a2929-e8c7-4cf5-9a96-06910e7fd5f6","59e7c2a8-5fb4-4243-8192-01a870d68055")


def fingerprint(path):
    data=path.read_bytes()
    return {"path":path.relative_to(ROOT).as_posix(),"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest()}


def archive():
    gallery=["# DShK M1938 visual references and review","",
        "Ten original photographs supplied by the user on 2026-11-27, preserved byte for byte. The references mix DShK variants and a commercial replica. Image 4 bears a Matrix Tactical Systems watermark. Exact source URLs and photographers were not supplied.","",
        "[Second modeling pass](source-research/revision-02.md) · [First-pass sources](source-research/source-notes.md) · [Model notes and reproduction](../../../docs/model-notes/dshk-m1938.md)",""]
    sources={}
    for i,uid in enumerate(IDS,1):
        path=CATEGORY/"supplied-references"/f"dshk-reference-{i:02d}.png"
        watermark="; Matrix Tactical Systems watermark" if i==4 else ""
        sources[path.relative_to(ARCHIVE).as_posix()]=f"User-supplied attachment codex-clipboard-{uid}.png (2026-11-27); original URL and photographer not supplied{watermark}"
        gallery += [f"## Supplied reference {i}","",f"![DShK reference {i}](supplied-references/dshk-reference-{i:02d}.png)",""]
    if (CATEGORY/"review-03/dshk-crew-review.mp4").exists():
        gallery += ["## Infantry crew and crouch revision","","[Crouch comparison](review-03/dshk-crew-crouch-comparison.jpg) · [Firing review](review-03/dshk-crew-review.mp4) · [Crew source notes](source-research/revision-03.md)",""]
    gallery += ["## Second modeling pass","","[Model comparison](review-02/dshk-model-comparison.jpg) · [Firing review](review-02/dshk-firing-review.mp4) · [Half-speed feed detail](review-02/dshk-belt-feed-half-speed.mp4)","","## Review files",""]
    for path in sorted(CATEGORY.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in (".png",".jpg",".jpeg",".gif",".mp4",".pdf"):continue
        rel=path.relative_to(ARCHIVE).as_posix()
        if rel not in sources:
            if path.parent.name=="taliban-crew-inputs":
                source="Baked from approved Taliban wardrobe study materials by Tools/export_riverfront_taliban_crew.py. Rocketbox-derived body and face under MIT. See source-research/revision-03.md."
            elif path.parent.name=="review-03":
                source="Rendered from DShK_M1938_Fire03.blend by Tools/review_riverfront_dshk_taliban.py and packaged with Tools/package_riverfront_dshk_taliban.py"
            elif path.parent.name=="standard-infantry-inputs":
                source=f"Tools/RiverfrontUSInfantryArt.zip:{path.name}; directly reused current standard infantry texture; Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT"
            elif "early-crew-blockout" in path.parts:
                source="Superseded early crew blockout; SourceAssets/Riverfront/DShK-M1938/Revisions/EarlyCrewBlockout01/; older procedural infantry replaced by current standard infantry at user's request"
            elif path.parent.name=="source-research":
                source="https://www.smallarmssurvey.org/sites/default/files/SAS_weapons-heavy-machine-guns-DShK.pdf ; Small Arms Survey, technical assistance National Firearms Centre/Royal Armouries UK; local PDF and rendered one-page identification sheet"
            elif path.parent.name=="review-01":
                source="First pass. Base source: SourceAssets/Riverfront/DShK-M1938/Revisions/FirstPass01/DShK_M1938.blend. Firing: SourceAssets/Riverfront/DShK-M1938/DShK_M1938_Fire01.blend"
            elif path.name in ("dshk-model-comparison.jpg","dshk-baseline-matched-side.png"):
                source="Matched side renders from the revision 01 baseline in Revisions/FirstPass01 and the revision 02 base scene"
            else:
                snapshot="Revisions/SecondPass02/" if (ASSETS/"Revisions/SecondPass02/DShK_M1938.blend").exists() else ""
                source=f"Second modeling pass. Rendered from SourceAssets/Riverfront/DShK-M1938/{snapshot}DShK_M1938.blend and DShK_M1938_Fire02.blend"
            sources[rel]=source
        if path.parent.name in ("review-01","review-02","review-03"):
            gallery += [f"[{path.parent.name} · {path.name}]({path.relative_to(CATEGORY).as_posix()})",""]
    (CATEGORY/"visual-references.md").write_text("\n".join(gallery),encoding="utf-8")
    path=ARCHIVE/"manifest.csv"
    with path.open(newline="",encoding="utf-8-sig") as f:
        reader=csv.DictReader(f);fields=reader.fieldnames;rows=[r for r in reader if r["category"]!="DShK-M1938"]
    for rel,source in sorted(sources.items()):
        file=ARCHIVE/rel
        rows.append(dict(category="DShK-M1938",section=file.parent.name,archive_path=rel,original_source=source,
                         bytes=file.stat().st_size,sha256=hashlib.sha256(file.read_bytes()).hexdigest()))
    with path.open("w",newline="",encoding="utf-8") as f:
        writer=csv.DictWriter(f,fieldnames=fields);writer.writeheader();writer.writerows(rows)
    for row in rows:
        if row["category"]!="DShK-M1938":continue
        data=(ARCHIVE/row["archive_path"]).read_bytes()
        assert len(data)==int(row["bytes"]) and hashlib.sha256(data).hexdigest()==row["sha256"]
    return len(sources)


def main():
    record_path=REVIEW/"model-animation-verification.json"
    record=json.loads(record_path.read_text(encoding="utf-8"))
    assert record["animated_scene_sha256"]==fingerprint(ASSETS/"DShK_M1938_Fire02.blend")["sha256"]
    data=(ASSETS/"DShK_M1938.glb").read_bytes()
    magic,version,size=struct.unpack_from("<4sII",data)
    assert magic==b"glTF" and version==2 and size==len(data)
    length=struct.unpack_from("<I",data,12)[0]
    model=json.loads(data[20:20+length])
    names={n.get("name","") for n in model["nodes"]}
    assert not any(name.startswith("STUDIO") for name in names)
    assert {"DShK_M1938_ART_ROOT","DShK_AZIMUTH","DShK_ELEVATION","DShK_RECOIL_SLIDE","DShK_MUZZLE",
            "Crew_gunner_ROOT","Crew_loader_ROOT"}<=names
    assert not model.get("animations")
    assert not model.get("skins"),"The static crew export must bake its posed skinning."
    assert all("uri" not in buffer for buffer in model["buffers"])
    assert record["base_glb_sha256"]==hashlib.sha256(data).hexdigest()
    textured=[m for m in model["materials"] if m.get("name","").startswith("DShK crew standard infantry") and "baseColorTexture" in m.get("pbrMetallicRoughness",{})]
    assert len(textured)==4,len(textured)
    for mat in textured:
        texture=mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]
        image=model["images"][model["textures"][texture]["source"]]
        assert "bufferView" in image and "uri" not in image
    record["standard_infantry_texture_check"]={"result":"PASS","embedded_textured_materials":[m["name"] for m in textured]}
    mesh_triangles=[sum(model["accessors"][p["indices"]]["count"]//3 for p in mesh["primitives"]) for mesh in model["meshes"]]
    record["static_export"]={"result":"PASS","mesh_count":len(model["meshes"]),"material_count":len(model["materials"]),
        "unique_mesh_triangles":sum(mesh_triangles),
        "scene_triangles_including_instances":sum(mesh_triangles[node["mesh"]] for node in model["nodes"] if "mesh" in node),
        "checks":["valid GLB header/length","embedded buffers","named gun and crew pivots","studio excluded","static export excludes firing effects"]}
    ffmpeg=imageio_ffmpeg.get_ffmpeg_exe()
    font=ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf",19)
    views=(("context","DShK | TWO-PERSON AA TEAM"),("detail","DShK | RECOIL, BELT FEED AND CASES"))
    for view,title in views:
        paths=sorted((FRAMES/view).glob("frame-*.jpg"))
        assert [p.name for p in paths]==[f"frame-{i:04d}.jpg" for i in range(192)]
        for path in paths:
            with Image.open(path) as frame:frame.load()
        output=REVIEW/f"dshk-{view}.mp4"
        subprocess.run([ffmpeg,"-y","-v","error","-xerror","-framerate","24","-i",str(FRAMES/view/"frame-%04d.jpg"),
            "-c:v","libx264","-crf","18","-pix_fmt","yuv420p","-movflags","+faststart",str(output)],check=True)
        subprocess.run([ffmpeg,"-v","error","-i",str(output),"-f","null","-"],check=True)
        frames=[]
        for i,path in enumerate(paths[::2]):
            with Image.open(path) as src:rendered=src.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            image=Image.new("RGB",(768,514),(12,21,27))
            image.paste(rendered,(0,34))
            draw=ImageDraw.Draw(image)
            caption="DShK | EJECTION AND EMPTY BELT" if view=="detail" and i/12>=3.5 else title
            draw.text((12,6),caption,font=font,fill=(194,211,218))
            t=i/12;phase="AIM" if t<2 else "BURST 1" if t<3.2 else "HOLD" if t<4 else "BURST 2" if t<4.8 else "REST"
            draw.text((568,6),f"{t:.2f}s",font=font,fill=(160,182,192))
            draw.text((659,6),phase,font=font,fill=(239,193,115) if phase.startswith("BURST") else (160,182,192))
            frames.append(image)
        output=REVIEW/f"dshk-{view}.gif"
        frames[0].save(output,save_all=True,append_images=frames[1:],duration=[80,80,90]*32,loop=0,optimize=True)
        with Image.open(output) as im:
            assert im.n_frames==96
            assert sum(im.seek(i) or im.info["duration"] for i in range(im.n_frames))==8000
    listing=FRAMES/"concat.txt"
    listing.write_text("\n".join(f"file '{(REVIEW/f'dshk-{view}.mp4').as_posix()}'" for view,_ in views)+"\n",encoding="utf-8")
    output=REVIEW/"dshk-firing-review.mp4"
    subprocess.run([ffmpeg,"-y","-v","error","-f","concat","-safe","0","-i",str(listing),
                    "-c","copy","-movflags","+faststart",str(output)],check=True)
    subprocess.run([ffmpeg,"-v","error","-i",str(output),"-f","null","-"],check=True)
    feed_clip=REVIEW/"dshk-belt-feed-half-speed.mp4"
    subprocess.run([ffmpeg,"-y","-v","error","-xerror","-ss","1.75","-i",str(REVIEW/"dshk-detail.mp4"),
        "-t","3.25","-vf","setpts=2*PTS,fps=24","-c:v","libx264","-crf","17","-pix_fmt","yuv420p",
        "-movflags","+faststart",str(feed_clip)],check=True)
    subprocess.run([ffmpeg,"-v","error","-xerror","-i",str(feed_clip),"-f","null","-"],check=True)
    sheet=Image.new("RGB",(1536,1030),(12,21,27));draw=ImageDraw.Draw(sheet)
    for row,view in enumerate(("context","detail")):
        for col,frame in enumerate((260,484)):
            with Image.open(REVIEW/f"dshk-firing-{view}-{frame:03d}.png") as src:
                image=src.convert("RGB").resize((768,480),Image.Resampling.LANCZOS)
            x,y=col*768,row*515;sheet.paste(image,(x,y+35))
            draw.text((x+12,y+7),f"{view.upper()} | {frame/FPS:.2f} SECONDS",font=font,fill=(194,211,218))
    sheet.save(REVIEW/"dshk-review-sheet.jpg",quality=95)
    comparison=Image.new("RGB",(1600,622),(12,21,27))
    draw=ImageDraw.Draw(comparison)
    for column,(filename,label) in enumerate((
        ("dshk-baseline-matched-side.png","FIRST PASS"),
        ("dshk-weapon-only-side.png","SECOND PASS"),
    )):
        with Image.open(REVIEW/filename) as source:
            comparison.paste(source.convert("RGB").resize((800,587),Image.Resampling.LANCZOS),(column*800,35))
        draw.text((column*800+14,7),label,font=font,fill=(194,211,218))
    comparison.save(REVIEW/"dshk-model-comparison.jpg",quality=95)
    inputs=ASSETS/"Inputs/StandardInfantry";inputs.mkdir(parents=True,exist_ok=True)
    maps=CATEGORY/"source-research/standard-infantry-inputs";maps.mkdir(parents=True,exist_ok=True)
    bundle=ROOT/"Tools/RiverfrontUSInfantryArt.zip"
    files=[]
    with ZipFile(bundle) as zip:
        for name in ("SK_USInfantry.glb","SM_USHead02.glb","SM_USHead07.glb","T_Face02.png","T_Face07.png","T_Uniform_PFC.png","T_Helmet.png","Microsoft-Rocketbox.txt"):
            dest=inputs/name;dest.write_bytes(zip.read(name));files.append(fingerprint(dest))
            if name.endswith((".png",".txt")):(maps/name).write_bytes(zip.read(name))
    provenance={"directly_reused_source":fingerprint(bundle),"source_snapshots":files,
        "reuse":"Current standard infantry body and full textured heads/covered helmets, equipment and backpacks. Native skinning retained in Blender; posed meshes baked for static GLB.",
        "credit":"Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT; license included beside asset",
        "model_generator":fingerprint(ROOT/"Tools/create_riverfront_dshk.py"),"crew_adapter":fingerprint(ROOT/"Tools/dshk_standard_crew.py")}
    (ASSETS/"source-provenance.json").write_text(json.dumps(provenance,indent=2)+"\n",encoding="utf-8")
    record["media_checks"]={"result":"PASS","frames_per_view":192,"video_fps":24,"seconds_per_view":8,
        "combined_seconds":16,"gif_frames_per_view":96,"gif_duration_ms":8000,"all_mp4_files_decode":True,
        "detail_camera_cut_seconds":3.5,"detail_camera_order":["feed side","ejection side"],
        "half_speed_feed_excerpt_seconds":3.25}
    record_path.write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    count=archive()
    (ASSETS/"model-info.json").write_text(json.dumps({"model":"DShK M1938 AA tripod with gunner/loader","revision":2,
        "coordinates":"metres, +X muzzle, +Z up; GLB converts to Y up","source_fps":120,"video_fps":24,
        "review_seconds":8,"firing_rounds":20,"status":"Standalone model and animation; no game integration",
        "static_export":record["static_export"]},indent=2)+"\n",encoding="utf-8")
    print(f"DShK GLB, crew/firing scene, two videos/GIFs and {count} archived media records verified.")


FPS=120
if __name__=="__main__":main()
