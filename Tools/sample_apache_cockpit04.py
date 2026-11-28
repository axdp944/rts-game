"""Quick side and quarter renders for the US-infantry-derived flight crew."""
import bpy
import create_riverfront_apache as art
import review_riverfront_apache_cockpit04 as review

review.REVIEW.mkdir(parents=True,exist_ok=True)
# Preserve the previous cockpit before replacing the current deliverable.
review.BACKUP.mkdir(parents=True,exist_ok=True)
for name in ("AH64_Apache.blend","AH64_Apache.glb","model-info.json"):
    if not (review.BACKUP/name).exists():
        review.shutil.copy2(review.ASSETS/name,review.BACKUP/name)
art.build()
scene,camera=art.studio()
for view in ("side","quarter","other-side"):
    review.render(scene,camera,view,"sample")
bpy.ops.wm.save_as_mainfile(filepath=str(review.ROOT/"Intermediate/ApacheCockpit04Sample.blend"))
print("Crew samples complete",flush=True)
