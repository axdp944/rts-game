"""Build the two reviewed infantry outfits and solve their DShK preview poses."""
import math
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

INPUTS = Path(__file__).resolve().parents[1] / "SourceAssets/Riverfront/DShK-M1938/Inputs/TalibanCrew"
AXES = Matrix(((0,0,-1,0),(-1,0,0,0),(0,1,0,0),(0,0,0,1)))
UP = Vector((0,0,1))
FORWARD = Vector((1,0,0))
SIDES = ("Left","Right")


def material(name, path=None):
    result=bpy.data.materials.new(name)
    result.use_nodes=True
    nodes=result.node_tree.nodes
    shader=nodes["Principled BSDF"]
    shader.inputs["Roughness"].default_value=.86
    if path:
        tex=nodes.new("ShaderNodeTexImage")
        tex.image=bpy.data.images.load(str(path),check_existing=True)
        tex.image.pack()
        result.node_tree.links.new(tex.outputs["Color"],shader.inputs["Base Color"])
    else:
        vertex=nodes.new("ShaderNodeVertexColor")
        vertex.layer_name="WardrobeColor"
        result.node_tree.links.new(vertex.outputs["Color"],shader.inputs["Base Color"])
        result.node_tree.links.new(vertex.outputs["Alpha"],shader.inputs["Roughness"])
    return result


def create(role, outfit, parent, *, inputs=INPUTS, wardrobe=None, close_hands=False):
    wardrobe = wardrobe or outfit
    data=np.load(inputs/f"{outfit}.npz")
    all_vertices=data["vertices"]
    faces=data["triangles"]
    used,indices=np.unique(faces.ravel(),return_inverse=True)
    verts=all_vertices[used]
    face_indices=indices.reshape(-1,3)
    uv=data["uv"][used]
    names=list(map(str,data["bone_names"]))
    points=verts[:,:3]@np.array(AXES.to_3x3()).T
    if wardrobe=="turban":
        # Tuck the existing tunic's upper edge under the shirt. Bind that edge
        # to the torso and blend back to the hip towards the billowing hem.
        hem=(uv[:,2]==0)&(verts[:,10]==names.index("Hips"))
        waist=np.clip((points[hem,2]-1.035)/.108,0,1)
        waist=waist*waist*(3-2*waist)
        points[hem,:2]*=(1-.31*waist)[:,None]
        upper_hem=hem.copy()
        upper_hem[hem]=waist>0
        verts[upper_hem,11]=names.index("Spine")
        verts[upper_hem,12]=waist[waist>0]
    normals=verts[:,3:6]@np.array(AXES.to_3x3()).T
    triangles=points[face_indices]
    winding=(np.cross(triangles[:,1]-triangles[:,0],triangles[:,2]-triangles[:,0])*
             normals[face_indices].sum(1)).sum(1)<0
    face_indices[winding]=face_indices[winding][:,[0,2,1]]
    origins={name:AXES@Vector(point) for name,point in zip(names,data["bone_origins"])}
    bones_used=set(map(int,verts[:,10:12].ravel()))
    armature=bpy.data.armatures.new(f"Crew {role} wardrobe armature")
    rig=bpy.data.objects.new(f"Crew_{role}_ROOT",armature)
    bpy.context.scene.collection.objects.link(rig)
    rig.parent=parent
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active=rig
    bpy.ops.object.mode_set(mode="EDIT")
    for index in sorted(bones_used):
        name=names[index]
        bone=armature.edit_bones.new(name)
        bone.head=origins[name]
        bone.tail=origins[name]+UP*.045
    bpy.ops.object.mode_set(mode="OBJECT")
    rest_rotations={bone.name:bone.matrix_local.to_quaternion().to_matrix().to_4x4() for bone in armature.bones}
    mesh=bpy.data.meshes.new(f"Crew {role} {outfit} wardrobe")
    mesh.from_pydata(points,[],face_indices)
    mesh.update()
    body=bpy.data.objects.new(mesh.name,mesh)
    bpy.context.scene.collection.objects.link(body)
    body.parent=rig
    body["source_asset"]=f"Tools/review_riverfront_taliban_infantry.py mesh_for({outfit})"
    body["outfit"]=outfit
    for label in ("Wardrobe","Cloth","Face"):
        path=inputs/f"{outfit}-{label.lower()}.jpg" if label!="Wardrobe" else None
        mesh.materials.append(material(f"{outfit} {label}",path))
    layer=uv[face_indices[:,0],2]
    mesh.polygons.foreach_set("material_index",np.where(layer>1,2,np.where(layer==1,1,0)).astype("i4"))
    mesh.polygons.foreach_set("use_smooth",np.ones(len(face_indices),bool))
    uv_layer=mesh.uv_layers.new(name="Infantry UV")
    uv_layer.data.foreach_set("uv",np.ascontiguousarray(uv[face_indices.ravel(),:2]).ravel())
    colors=mesh.color_attributes.new(name="WardrobeColor",type="FLOAT_COLOR",domain="POINT")
    colors.data.foreach_set("color",np.ascontiguousarray(verts[:,6:10]).ravel())
    mesh.normals_split_custom_set_from_vertices(normals.tolist())
    groups={index:body.vertex_groups.new(name=names[index]) for index in bones_used}
    for i,vertex in enumerate(verts):
        blend=float(vertex[12])
        groups[int(vertex[10])].add([i],1-blend,"ADD")
        if blend>0:
            groups[int(vertex[11])].add([i],blend,"ADD")
    modifier=body.modifiers.new("Wardrobe skinning","ARMATURE")
    modifier.object=rig
    for bone in rig.pose.bones:
        bone.rotation_mode="QUATERNION"
    curl=[AXES@Matrix(matrix)@AXES.inverted() for matrix in data["finger_curl"]]
    if role=="gunner" or close_hands:
        curl=grip_curl(names,origins,curl,data["parents"])
    return {"rig":rig,"body":body,"rest":origins,"rest_rot":rest_rotations,
            "bones":names,"parents":data["parents"],"curl":curl}


def grip_curl(names, origins, idle, parents):
    """Close the four fingers towards the palm while keeping the source thumb pose."""
    result=list(idle)
    folds={}
    for index,name in enumerate(names):
        if not name.startswith(("LeftHand","RightHand")) or "Thumb" in name:
            continue
        if name.endswith(("1","2","3")):
            parent_fold=folds.get(parents[index],Matrix.Identity(4))
            joint=parent_fold@idle[index]@origins[name]
            children=np.flatnonzero(parents==index)
            if len(children):
                child=int(children[0])
                tip=parent_fold@idle[child]@origins[names[child]]
                flex_axis=(tip-joint).cross(-UP)
                if flex_axis.length>.00001:
                    turn=Quaternion(flex_axis.normalized(),{"1":.52,"2":.48,"3":.26}[name[-1]])
                    parent_fold=transform(joint,joint,turn)@parent_fold
            folds[index]=parent_fold
            result[index]=parent_fold@idle[index]
        elif parents[index] in folds:
            result[index]=folds[parents[index]]@idle[index]
    return result


def joint_between(start, end, upper, lower, bend):
    delta=end-start
    axis=delta.normalized()
    distance=max(abs(upper-lower)+.001,min(delta.length,upper+lower-.001))
    along=(upper*upper-lower*lower+distance*distance)/(2*distance)
    projected=bend-axis*bend.dot(axis)
    return start+axis*along+projected.normalized()*math.sqrt(max(0,upper*upper-along*along))


def rotation_from(rest_axis, target_axis, rest_hint, target_hint):
    # A second direction stabilizes limb roll as the elbow or knee bends.
    def basis(axis,hint):
        f=axis.normalized()
        up=(hint-f*hint.dot(f)).normalized()
        return Matrix((f,up,f.cross(up))).transposed()
    return (basis(target_axis,target_hint)@basis(rest_axis,rest_hint).transposed()).to_quaternion()


def at(origin, rotation):
    return Matrix.Translation(origin)@rotation.to_matrix().to_4x4()


def transform(rest, target, rotation):
    return at(target,rotation)@Matrix.Translation(-rest)


def shoulder_offsets(crew, side):
    """Sample the front of each shoulder inside the wood pads."""
    origin=crew["rest"][side+"Arm"]
    return Vector((.075,math.copysign(.122,origin.y)-origin.y,.004))


def feet_for(crew, center, yaw, stance):
    rotation=Quaternion(UP,yaw)
    return {side:(Vector(center)+rotation@Vector((x,y,crew["rest"][side+"Foot"].z-.0075)),rotation)
            for side,(x,y) in zip(SIDES,stance)}


def pose(crew, hip, torso_rotation, feet, yaw, grips=None, frame=None, *, approaches=None, head_angles=None):
    rest=crew["rest"]
    body=transform(rest["Hips"],hip,torso_rotation)
    posed={name:body for name in ("Hips","Spine","Spine1","Spine2","Neck","LeftShoulder","RightShoulder")}
    swivel=Quaternion(UP,yaw)
    heading=swivel@FORWARD
    head_look=swivel@Quaternion((0,1,0),-.12 if grips else .13)
    if head_angles is not None:
        head_look=swivel@Quaternion(UP,head_angles[0])@Quaternion((0,1,0),head_angles[1])
    head_position=body@rest["Head"]
    if grips:
        head_position-=heading*.035
    posed["Head"]=transform(rest["Head"],head_position,head_look)
    knees={}
    hip_rotation=swivel@Quaternion((0,1,0),-.10)
    pelvis=transform(rest["Hips"],hip,hip_rotation)
    posed["Hips"]=pelvis
    for side in SIDES:
        name=side+"UpLeg"
        knee_name=side+"Leg"
        foot_name=side+"Foot"
        upper=pelvis@rest[name]
        foot,foot_rotation=feet[side]
        spread=.18 if side=="Left" else -.18
        knee=joint_between(upper,foot,(rest[knee_name]-rest[name]).length,
                           (rest[foot_name]-rest[knee_name]).length,
                           swivel@Vector((1,spread,0)))
        knees[side]=(upper,knee)
        for bone,child,start,end in ((name,knee_name,upper,knee),(knee_name,foot_name,knee,foot)):
            turn=rotation_from(rest[child]-rest[bone],end-start,FORWARD,heading)
            posed[bone]=transform(rest[bone],start,turn)
        posed[foot_name]=transform(rest[foot_name],foot,foot_rotation)

    hands={}
    for side in SIDES:
        arm,fore,hand=(side+part for part in ("Arm","ForeArm","Hand"))
        shoulder=body@rest[arm]
        outward=swivel@Vector((0,1 if side=="Left" else -1,0))
        approach=heading if grips else (heading-UP*.55).normalized()
        if approaches is not None:
            approach=approaches[side].normalized()
        target=grips[side] if grips else knees[side][0].lerp(knees[side][1],.72)+UP*.055
        wrist=target-approach*.062
        elbow=joint_between(shoulder,wrist,(rest[fore]-rest[arm]).length,(rest[hand]-rest[fore]).length,
                            -UP+outward*.44)
        arm_turn=rotation_from(rest[fore]-rest[arm],elbow-shoulder,-UP,-UP)
        fore_turn=rotation_from(rest[hand]-rest[fore],wrist-elbow,-UP,-UP)
        palm_hint=-outward if grips else -UP
        hand_turn=rotation_from(rest[hand]-rest[fore],approach,-UP,palm_hint)
        posed[arm]=transform(rest[arm],shoulder,arm_turn)
        posed[fore]=transform(rest[fore],elbow,fore_turn)
        posed[hand]=transform(rest[hand],wrist,hand_turn)
        hands[side]=(elbow,wrist,target,approach)

    for i,name in enumerate(crew["bones"]):
        if name in posed:
            continue
        parent=crew["parents"][i]
        inherited=posed.get(crew["bones"][parent],Matrix.Identity(4)) if parent>=0 else Matrix.Identity(4)
        if name.startswith(("LeftHand","RightHand")):
            hand_name=name.split("Hand")[0]+"Hand"
            inherited=posed[hand_name]@crew["curl"][i]
        posed[name]=inherited
    for bone in crew["rig"].pose.bones:
        bone.matrix=posed[bone.name]@Matrix.Translation(rest[bone.name])@crew["rest_rot"][bone.name]
        if frame is not None:
            bone.keyframe_insert("location",frame=frame)
            bone.keyframe_insert("rotation_quaternion",frame=frame)
    return hands
