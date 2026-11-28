"""Blender mesh primitives for the Riverfront equipment authoring tools."""

import bpy
from mathutils import Vector

PARTS = []


def material(name, color, metal=0.0, rough=0.5, weather=False):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1)
    m.use_nodes = True
    nodes = m.node_tree.nodes
    bsdf = nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    if weather:
        tex = nodes.new("ShaderNodeTexNoise")
        tex.inputs["Scale"].default_value = 42
        tex.inputs["Detail"].default_value = 2
        ramp = nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.15
        ramp.color_ramp.elements[0].color = (*[v * .67 for v in color], 1)
        ramp.color_ramp.elements[1].position = .85
        ramp.color_ramp.elements[1].color = (*[v * 1.23 for v in color], 1)
        m.node_tree.links.new(tex.outputs["Fac"], ramp.inputs[0])
        m.node_tree.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = .065
        bump.inputs["Distance"].default_value = .006
        m.node_tree.links.new(tex.outputs["Fac"], bump.inputs["Height"])
        m.node_tree.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m



def finish(obj, mat, bevel=0, smooth=False, part=True):
    obj.data.materials.append(mat)
    if bevel:
        mod = obj.modifiers.new("Manufactured edge radii", "BEVEL")
        mod.width, mod.segments = bevel, 2
        mod = obj.modifiers.new("Weighted corner normals", "WEIGHTED_NORMAL")
    if smooth:
        for p in obj.data.polygons:
            p.use_smooth = True
    if part:
        PARTS.append(obj)
    return obj



def mesh(name, vertices, faces, mat, bevel=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    # Recalculate winding so both studio and exported backface culling agree.
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.select_set(False)
    return finish(obj, mat, bevel)



def box(name, loc, scale, mat, bevel=.025):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    obj = bpy.context.object
    obj.name, obj.dimensions = name, scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.select_set(False)
    return finish(obj, mat, bevel)



def cylinder(name, a, b, radius, mat, r2=None, sides=20):
    delta = Vector(b) - Vector(a)
    bpy.ops.mesh.primitive_cone_add(vertices=sides, radius1=radius,
                                  radius2=radius if r2 is None else r2,
                                  depth=delta.length, location=(Vector(a) + Vector(b)) / 2)
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = delta.to_track_quat("Z", "Y").to_euler()
    obj.select_set(False)
    return finish(obj, mat, bevel=.008 if radius > .05 else 0, smooth=True)



def line(name, points, radius, mat):
    for i, (a, b) in enumerate(zip(points, points[1:])):
        cylinder(f"{name}.{i}", a, b, radius, mat, sides=8)



def loft(name, sections, mat, bevel=.02):
    """X, half width, bottom, top; chamfered octagonal fuselage sections."""
    verts = []
    for x, w, bottom, top in sections:
        h = top-bottom
        verts.extend([(x, y, z) for y, z in [
            (-w*.68, bottom), (w*.68, bottom), (w, bottom+h*.24),
            (w, top-h*.24), (w*.68, top), (-w*.68, top),
            (-w, top-h*.24), (-w, bottom+h*.24)]])
    faces = [tuple(range(7, -1, -1))]
    for i in range(len(sections)-1):
        faces += [(i*8+j, i*8+(j+1)%8, (i+1)*8+(j+1)%8, (i+1)*8+j) for j in range(8)]
    faces.append(tuple(range(len(verts)-8, len(verts))))
    return mesh(name, verts, faces, mat, bevel)
