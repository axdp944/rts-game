"""Archive supplied Apache references and package/record the standalone review.

Run in the ApacheArtPython environment. Original attachments are copied byte for
byte; subsequent invocations reuse archived originals if temporary files are gone.
All manifest paths are relative to ReferenceArchive/Riverfront.
"""

import argparse
import csv
import hashlib
import json
import shutil
import struct
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
import imageio_ffmpeg
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "ReferenceArchive/Riverfront"
CATEGORY = ARCHIVE / "Apache"
REVIEW = CATEGORY / "studio-reviews"
SOURCES = [
    "94451389-58b6-4f05-884a-cff7a7e09a88",
    "f43519b4-2077-414d-a19e-40b98e420cd4",
    "860f6000-008a-4db4-8f7f-552724d48ed3",
    "d6abda19-661d-4807-9438-ac386e0f7958",
    "960ffcd3-7655-4b3a-8f41-8c3a0c5a84b8",
    "480a0ed8-86cc-4cf5-8de9-8fa4dc941475",
    "2f453535-a010-4a64-9ea5-abaea5dfd026",
    "f8dcb81a-ea18-403d-b231-d31747689f20",
]


def verify_model():
    data=(ROOT/"SourceAssets/Riverfront/Apache/AH64_Apache.glb").read_bytes()
    magic,version,size=struct.unpack_from("<4sII",data)
    assert magic==b"glTF" and version==2 and size==len(data)
    length,kind=struct.unpack_from("<I4s",data,12)
    assert kind==b"JSON"
    model=json.loads(data[20:20+length])
    assert all("uri" not in b for b in model["buffers"])
    assert all("STUDIO" not in n.get("name","") for n in model["nodes"])
    names={n.get("name") for n in model["nodes"]}
    assert {"AH64_Apache_ART_ROOT","MainRotor_PIVOT","TailRotor_PIVOT","ChinGun_PIVOT"}<=names
    bounds=[]
    blades=[]
    def matrix(node):
        if "matrix" in node:
            return np.array(node["matrix"]).reshape(4,4).T
        m=np.eye(4)
        x,y,z,w=node.get("rotation",[0,0,0,1])
        m[:3,:3]=[[1-2*y*y-2*z*z,2*x*y-2*z*w,2*x*z+2*y*w],
                  [2*x*y+2*z*w,1-2*x*x-2*z*z,2*y*z-2*x*w],
                  [2*x*z-2*y*w,2*y*z+2*x*w,1-2*x*x-2*y*y]]
        m[:3,:3]=m[:3,:3]@np.diag(node.get("scale",[1,1,1]))
        m[:3,3]=node.get("translation",[0,0,0])
        return m
    def visit(index,parent):
        node=model["nodes"][index]
        world=parent@matrix(node)
        if "mesh" in node:
            for primitive in model["meshes"][node["mesh"]]["primitives"]:
                a=model["accessors"][primitive["attributes"]["POSITION"]]
                corners=np.array([[x,y,z,1] for x in (a["min"][0],a["max"][0])
                                 for y in (a["min"][1],a["max"][1]) for z in (a["min"][2],a["max"][2])])
                points=(world@corners.T).T[:,:3]
                bounds.extend(points)
                if "Main composite rotor blade" in node.get("name",""):
                    assert points[:,1].min()>4.0 and points[:,1].max()<4.6
                    blades.append(node["name"])
        for child in node.get("children",[]):
            visit(child,world)
    for index in model["scenes"][model.get("scene",0)]["nodes"]:
        visit(index,np.eye(4))
    bounds=np.array(bounds)
    assert np.isfinite(bounds).all() and len(blades)==4
    info={"result":"PASS","glb_sha256":hashlib.sha256(data).hexdigest(),
          "bounds_min_y_up_m":bounds.min(0).round(4).tolist(),
          "bounds_max_y_up_m":bounds.max(0).round(4).tolist(),
          "mesh_count":len(model["meshes"]),"material_count":len(model["materials"]),
          "checks":["valid GLB header and byte length","embedded buffers","named pivots", "studio excluded",
                    "finite world bounds","four rotor blades at correct height after exported parenting"]}
    info_path=ROOT/"SourceAssets/Riverfront/Apache/model-info.json"
    current_revision=json.loads(info_path.read_text()).get("shell_revision",1) if info_path.exists() else 1
    revision_review=CATEGORY/("landing-gear-review-05" if current_revision>=5 else "cockpit-review-04" if current_revision>=4 else "cockpit-review-03" if current_revision>=3 else "base-model-review-02")
    verification_folder=revision_review if revision_review.exists() else REVIEW
    (verification_folder/"model-verification.json").write_text(json.dumps(info,indent=2)+"\n",encoding="utf-8")
    print("GLB verification passed.")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--attachment-root", type=Path, default=Path.home()/"AppData/Local/Temp")
    parser.add_argument("--encode", action="store_true")
    args = parser.parse_args()
    refs = CATEGORY / "supplied-references"
    refs.mkdir(parents=True, exist_ok=True)
    REVIEW.mkdir(parents=True, exist_ok=True)
    verify_model()
    sources = {}
    for i, uid in enumerate(SOURCES, 1):
        name = f"codex-clipboard-{uid}.png"
        dest = refs / f"apache-reference-{i:02d}.png"
        if not dest.exists():
            shutil.copy2(args.attachment_root / name, dest)
        sources[dest.relative_to(ARCHIVE).as_posix()] = f"User-supplied attachment: {name} (image {i}; photographer and original URL unknown)"
    gallery = ["# Apache visual references and review", "",
        "Eight images supplied by the user on 2026-11-27. Original source URLs, photographers and reuse licenses were not supplied. All originals are preserved byte for byte. Photos 2 and 4 show the same aircraft photograph at different resolutions. Image 6 appears to be a rendered illustration; it is treated as a silhouette cue. These references informed original geometry; no photo pixels were used as textures.", "",
        "The art study combines the radar-equipped silhouette in images 3, 6, 7 and 8 with the fuselage, engines and undercarriage shown in images 1, 2 and 4. It is not an exact airframe/production-block reconstruction.", ""]
    for i in range(1, 9):
        gallery += [f"## Supplied image {i}", "", f"![Apache reference {i}](supplied-references/apache-reference-{i:02d}.png)", ""]
    if args.encode:
        frames = ROOT/"Intermediate/ApacheTurntableFrames"
        files = sorted(frames.glob("frame-*.png"))
        if not files:
            raise RuntimeError("No turntable frames found. Run the generator with --turntable first.")
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(), "-y", "-framerate", "18", "-i", str(frames/"frame-%04d.png"),
                        "-c:v", "libx264", "-crf", "19", "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(REVIEW/"apache-turntable.mp4")], check=True)
        # Animated image is the reliable inline preview in Codex; MP4 is also kept.
        previews=[]
        for file in files[::2]:
            with Image.open(file) as im:
                frame=im.convert("RGB").resize((768,512),Image.Resampling.LANCZOS)
                previews.append(frame)
        previews[0].save(REVIEW/"apache-turntable.gif",save_all=True,append_images=previews[1:],duration=112,loop=0,optimize=True)
    views = [("apache-hero.png","FRONT QUARTER"),("apache-side.png","SIDE PROFILE"),
             ("apache-rear.png","REAR QUARTER"),("apache-detail.png","COCKPIT AND STORES")]
    if all((REVIEW/name).exists() for name,_ in views):
        sheet=Image.new("RGB",(1600,1136),(13,22,29))
        fontpath=Path("C:/Windows/Fonts/bahnschrift.ttf")
        font=ImageFont.truetype(str(fontpath),22) if fontpath.exists() else ImageFont.load_default()
        draw=ImageDraw.Draw(sheet)
        for i,(name,title) in enumerate(views):
            x=(i%2)*800
            y=(i//2)*568
            with Image.open(REVIEW/name) as im:
                im=im.convert("RGB").resize((800,533),Image.Resampling.LANCZOS)
                sheet.paste(im,(x,y+35))
            draw.text((x+22,y+8),title,font=font,fill=(185,204,211))
        sheet.save(REVIEW/"apache-review-sheet.jpg",quality=94)
    gallery += ["## Model review", "", "Generated review images and animation of the actual Blender/GLB geometry; these are not concept paintings.", ""]
    for file in sorted(REVIEW.iterdir()):
        if file.suffix.lower() in (".png", ".jpg", ".gif", ".mp4"):
            baseline="SourceAssets/Riverfront/Apache/Revisions/Base01/AH64_Apache.blend" if (ROOT/"SourceAssets/Riverfront/Apache/Revisions/Base01/AH64_Apache.blend").exists() else "SourceAssets/Riverfront/Apache/AH64_Apache.blend"
            sources[file.relative_to(ARCHIVE).as_posix()] = f"Generated from {baseline} by Tools/create_riverfront_apache.py and Tools/package_riverfront_apache_review.py"
            gallery += [f"[{file.name}](studio-reviews/{file.name})", ""]
    gallery += ["## Rotor and hover animation", "",
                "[Animation sources](source-research/rotor-animation-sources.md) · [Animation todo](../../../docs/plans/apache-animation-todo.md)", ""]
    # Preserve all Apache revision media when refreshing the common manifest.
    # Other categories and earlier Apache captures retain their source records.
    with (ARCHIVE/"manifest.csv").open(newline="",encoding="utf-8-sig") as file:
        previous={r["archive_path"]:r["original_source"] for r in csv.DictReader(file) if r["category"]=="Apache"}
    for file in sorted(CATEGORY.rglob("*")):
        if file.is_file() and file.suffix.lower() in (".png",".jpg",".jpeg",".gif",".mp4",".pdf"):
            rel=file.relative_to(ARCHIVE).as_posix()
            if rel not in sources:
                if file.parent.name=="cockpit-corrections-03":
                    original={"01":"7a07a062-b492-4cc0-b315-9661105c13f0","02":"8cb762c0-baef-4e01-ab1a-3245b46ddf6a","03":"40796fe2-d81b-4937-8488-36a9e3c588cd","04":"b79b12ed-9dbe-4888-8fb3-476b20021e00","05":"52c226a9-6a5d-492a-964a-03f8e30e6d40"}
                    source=f"User-supplied attachment: codex-clipboard-{original[file.stem[-2:]]}.png (cockpit and crew references, 2026-11-27; original URL not supplied)"
                elif file.parent.name=="landing-gear-05":
                    original={"01":"27c51f86-2af9-4d63-90f5-2b35bea4c4b4","02":"f25a3bc3-7b70-4c9e-bb35-0971b8a9c36d","03":"106ec4ea-f921-4976-a545-16f1e9296a39"}
                    source=f"User-supplied attachment: codex-clipboard-{original[file.stem[-2:]]}.png (landing gear references, 2026-11-27; photographer and original URL not supplied)"
                elif file.parent.name=="rocket-review-01":
                    source="Generated from SourceAssets/Riverfront/Apache/AH64_Apache_Rockets01.blend by Tools/animate_riverfront_apache_rockets.py and Tools/package_riverfront_apache_rockets.py; current shell revision 05, independent rocket-only preview"
                elif file.name.startswith("Hydra-70-GDOTS"):
                    source="https://www.gdots.com/wp-content/uploads/2026/10/400003512-Hydra-70-Product-Brochure-2026-10.pdf ; General Dynamics Ordnance and Tactical Systems"
                elif file.parent.name=="landing-gear-review-05":
                    source="Generated by Tools/review_riverfront_apache_gear05.py and Tools/package_riverfront_apache_gear05.py; before: Revisions/Base04/AH64_Apache.blend; after: current AH64_Apache.blend; firing: AH64_Apache_ChainGun06.blend under SourceAssets/Riverfront/Apache/"
                elif file.name.startswith("AH64-") and file.parent.name=="source-research":
                    source="https://www.govinfo.gov/content/pkg/GOVPUB-D101-PURL-LPS37172/pdf/GOVPUB-D101-PURL-LPS37172.pdf ; US Department of the Army TM 1-1520-264-23 (1996, Change 1 2000); diagram captures: Figure 4-25 PDF page 269 and Figure 4-1 Sheet 2 PDF page 214"
                elif file.parent.name=="cockpit-review-04":
                    after="Revisions/Base04/AH64_Apache.blend" if (ROOT/"SourceAssets/Riverfront/Apache/Revisions/Base04/AH64_Apache.blend").exists() else "AH64_Apache.blend"
                    source=f"Generated by Tools/review_riverfront_apache_cockpit04.py and Tools/package_riverfront_apache_cockpit04.py; before: Revisions/Base03/AH64_Apache.blend; after: {after}; firing: AH64_Apache_ChainGun05.blend under SourceAssets/Riverfront/Apache/"
                elif file.parent.name=="cockpit-review-03":
                    after="Revisions/Base03/AH64_Apache.blend" if (ROOT/"SourceAssets/Riverfront/Apache/Revisions/Base03/AH64_Apache.blend").exists() else "AH64_Apache.blend"
                    source=f"Generated by Tools/review_riverfront_apache_cockpit03.py and Tools/package_riverfront_apache_cockpit03.py; before: Revisions/Base02/AH64_Apache.blend; after: {after}; firing: AH64_Apache_ChainGun04.blend under SourceAssets/Riverfront/Apache/"
                elif file.parent.name=="flight-crew-infantry":
                    source=f"Tools/RiverfrontUSInfantryArt.zip:{file.name}; approved US infantry texture used directly on Apache crew; Microsoft Rocketbox, Copyright (c) 2020 Microsoft, MIT"
                elif file.parent.name=="base-corrections-02":
                    original={"01":"98c442a3-7e6a-48a3-8b6b-921d8f07ddb6","02":"1a4fdf0d-8e7f-49c8-93bc-cdbc3f2977ed","03":"9eff543a-9ec3-4913-a507-890517b4eba0"}
                    uid=original[file.stem[-2:]]
                    source=f"User-supplied attachment: codex-clipboard-{uid}.png (base correction references, 2026-11-27; original URL not provided)"
                elif file.parent.name=="base-model-review-02":
                    after="Revisions/Base02/AH64_Apache.blend" if (ROOT/"SourceAssets/Riverfront/Apache/Revisions/Base02/AH64_Apache.blend").exists() else "AH64_Apache.blend"
                    source=f"Generated by Tools/review_riverfront_apache_base02.py and Tools/package_riverfront_apache_base02.py; before: Revisions/Base01/AH64_Apache.blend; after: {after}; firing pose: AH64_Apache_ChainGun03.blend under SourceAssets/Riverfront/Apache/"
                elif file.name=="M230-Northrop-Grumman-2023.pdf":
                    source="https://cdn.northropgrumman.com/-/media/wp-content/uploads/M230-30mm-Bushmaster-Chain-Gun.pdf"
                elif file.parent.name=="chain-gun-review-02":
                    source="Generated from SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun02.blend by Tools/animate_riverfront_apache_gun_ejection.py and Tools/package_riverfront_apache_gun.py --revision 02"
                elif file.parent.name.startswith("chain-gun-review"):
                    source="Generated from SourceAssets/Riverfront/Apache/AH64_Apache_ChainGun01.blend by Tools/animate_riverfront_apache_gun.py and Tools/package_riverfront_apache_gun.py"
                else:
                    source="Generated from SourceAssets/Riverfront/Apache/AH64_Apache_Hover01.blend by Tools/animate_riverfront_apache.py and Tools/package_riverfront_apache_hover.py"
                sources[rel]=source if file.parent.name in ("base-model-review-02","cockpit-review-03","cockpit-review-04") else previous.get(rel,source)
            if file.parent.name.startswith("hover-review"):
                gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["## Chain-gun animation", "", "[Weapon animation source notes](source-research/chain-gun-animation-sources.md)", ""]
    for file in sorted(CATEGORY.glob("chain-gun-review-*/*")):
        if file.suffix.lower() in (".png",".jpg",".gif",".mp4"):
            gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["## Base shape correction 02", "", "[Correction reference notes](source-research/base-shape-corrections-02.md)", ""]
    for i in range(1,4):
        gallery += [f"![Base correction reference {i}](supplied-references/base-corrections-02/apache-correction-reference-{i:02d}.png)", ""]
    for file in sorted(CATEGORY.glob("base-model-review-02/*")):
        if file.suffix.lower() in (".png",".jpg",".gif",".mp4"):
            gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["## Cockpit and crew correction 03", "", "[Cockpit reference notes](source-research/cockpit-corrections-03.md)", ""]
    for i in range(1,6):
        gallery += [f"![Cockpit reference {i}](supplied-references/cockpit-corrections-03/apache-cockpit-reference-{i:02d}.png)", ""]
    for file in sorted(CATEGORY.glob("cockpit-review-03/*")):
        if file.suffix.lower() in (".png",".jpg",".gif",".mp4"):
            gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["## Crew and window refinement 04", "", "[Reference and direct asset-use notes](source-research/cockpit-crew-refinement-04.md)", ""]
    for file in sorted(CATEGORY.glob("cockpit-review-04/*")):
        if file.suffix.lower() in (".png",".jpg",".gif",".mp4"):
            gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["## Landing gear correction 05", "", "[Reference and geometry notes](source-research/landing-gear-correction-05.md)", ""]
    for i in range(1,4):
        gallery += [f"![Landing gear reference {i}](supplied-references/landing-gear-05/apache-landing-gear-reference-{i:02d}.png)", ""]
    for file in sorted(CATEGORY.glob("landing-gear-review-05/*")):
        if file.suffix.lower() in (".png",".jpg",".gif",".mp4"):
            gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["## Rocket animation 01", "", "[Rocket reference and timing notes](source-research/rocket-animation-sources-01.md)", ""]
    for file in sorted(CATEGORY.glob("rocket-review-01/*")):
        if file.suffix.lower() in (".png",".jpg",".gif",".mp4"):
            gallery += [f"[{file.name}]({file.relative_to(CATEGORY).as_posix()})", ""]
    gallery += ["[Model notes and reproduction steps](../../../docs/model-notes/apache.md)", ""]
    (CATEGORY/"visual-references.md").write_text("\n".join(gallery),encoding="utf-8")
    manifest=ARCHIVE/"manifest.csv"
    with manifest.open(newline="",encoding="utf-8-sig") as file:
        reader=csv.DictReader(file)
        fields=reader.fieldnames
        rows=[row for row in reader if row["category"]!="Apache"]
    for rel,source in sorted(sources.items()):
        file=ARCHIVE/rel
        rows.append(dict(category="Apache",section=file.parent.name,archive_path=rel,
                         original_source=source,bytes=file.stat().st_size,sha256=hashlib.sha256(file.read_bytes()).hexdigest()))
    with manifest.open("w",newline="",encoding="utf-8") as file:
        writer=csv.DictWriter(file,fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)
    print(f"Archived and checksummed {len(sources)} Apache media files.")


if __name__ == "__main__":
    main()
