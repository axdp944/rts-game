"""Refresh the Apache static shell, cockpit and crew without altering the rig."""

from pathlib import Path
import bpy
from mathutils import Matrix

BASE=Path(__file__).resolve().parents[1]/"SourceAssets/Riverfront/Apache/AH64_Apache.blend"
PREFIXES=("Avionics cheek","Cheek ","Turboshaft nacelle","Intake ","Exhaust ",
          "Nacelle panel joint","Engine access latch","Upper engine grab rail",
          "Armored forward fuselage","Stepped tandem cockpit shell","Cockpit ",
          "Canopy ","Door grab handle","Gunner forward windscreen","Gunner upper ",
          "Windscreen ","Pilot roof glazing","Roof rails","Cabin ","Crew ",
          "Main gear ","Trailing gear brace","Gear axle","Main landing wheel")


def is_shell_part(name):
    return name.startswith(PREFIXES)


def refresh_current_shell():
    root=bpy.data.objects["AH64_Apache_ART_ROOT"]
    for obj in list(bpy.context.scene.objects):
        if is_shell_part(obj.name):
            bpy.data.objects.remove(obj,do_unlink=True)
    with bpy.data.libraries.load(str(BASE),link=False) as (source,dest):
        dest.objects=[name for name in source.objects if is_shell_part(name)]
    imported=[]
    for obj in dest.objects:
        if obj is None:
            continue
        basis=obj.matrix_basis.copy()
        bpy.context.scene.collection.objects.link(obj)
        obj.parent=root
        obj.matrix_parent_inverse=Matrix.Identity(4)
        obj.matrix_basis=basis
        imported.append(obj)
    root["apache_shell_revision"]=5
    bpy.context.view_layer.update()
    return imported
