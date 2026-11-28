"""Export the approved turban and pakol studies with their surface colors and skin weights."""
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt

from review_riverfront_taliban_infantry import OUTFITS, make_shader, mesh_for, studio
from rig import names, parents, rest, sample, inverse

OUTPUT = Path(__file__).resolve().parents[1] / "SourceAssets/Riverfront/DShK-M1938/Inputs/TalibanCrew"


class MaterialSource:
    def program(self, *, vertex_shader, fragment_shader):
        return fragment_shader


def bake_program():
    shader = make_shader(MaterialSource())
    noise = shader[shader.index("float hash3"):shader.index("void main()")]
    surface = shader[shader.index("float grain="):shader.index("vec3 radiance=")]
    return studio.ctx.program(
        vertex_shader="""#version 330
        in vec3 xyz,uv; in vec4 color; out vec3 ref,texcoord; out vec4 tint;
        void main(){ref=xyz;texcoord=uv;tint=color;gl_Position=vec4(2.*uv.xy-1.,0,1);}""",
        fragment_shader="""#version 330
        in vec3 ref,texcoord; in vec4 tint; out vec4 result;
        uniform vec3 lip,hairTone; uniform vec4 whiskers;
        uniform float beard,joinedBeard; uniform int rank;
        uniform sampler2DArray albedo;
        """ + noise + "void main(){" + surface +
        "result=vec4(pow(max(base,vec3(0)),vec3(1./2.2)),1);}",
    )


def bake_map(outfit, vertices, uv, triangles, shader, path):
    studio.select_grooming(outfit.head)
    shader["lip"].value = studio.body["lip"].value
    shader["hairTone"].value = (.023,.015,.010)
    joined = outfit.variant in ("turban", "pakol")
    shader["whiskers"].value = (0. if joined else .031,.008,.004,float(outfit.head))
    shader["joinedBeard"].value = (1.4 if outfit.variant=="turban" else 1.) if joined else 0.
    shader["beard"].value = 0. if joined else outfit.beard
    shader["rank"].value = 0
    shader["albedo"].value = 1
    attrs=np.column_stack((vertices[:,:3],uv,vertices[:,6:10])).astype("f4")
    buffer=studio.ctx.buffer(attrs.tobytes())
    indices=studio.ctx.buffer(triangles.astype("u4").tobytes())
    mesh=studio.ctx.vertex_array(shader,[(buffer,"3f 3f 4f","xyz","uv","color")],indices)
    size=1024
    target=studio.ctx.simple_framebuffer((size,size))
    target.use()
    target.clear(0,0,0,0)
    studio.ctx.disable(studio.gl.DEPTH_TEST | studio.gl.CULL_FACE)
    studio.texture.use(1)
    mesh.render()
    rgba=np.frombuffer(target.read(components=4,alignment=1),np.uint8).reshape(size,size,4)
    holes=rgba[:,:,3]==0
    assert .02 < (~holes).mean() < 1
    fill=distance_transform_edt(holes,return_distances=False,return_indices=True)
    Image.fromarray(rgba[fill[0],fill[1],:3][::-1]).save(path,quality=96)
    for resource in (mesh,indices,buffer,target):
        resource.release()


def export(output=OUTPUT, outfits=None, *, include_stowed_weapon=True):
    if outfits is None:
        outfits = [(outfit.variant, outfit) for outfit in OUTFITS[:2]]
    output.mkdir(parents=True,exist_ok=True)
    shader=bake_program()
    named_nodes={index:name for name,index in names.items()}
    bone_names=[named_nodes[i] for i in sorted(named_nodes)]
    assert sorted(named_nodes)==list(range(len(rest)))
    idle=sample("Idle",.3)
    finger_curl=np.tile(np.eye(4),(len(rest),1,1))
    for side in ("Left","Right"):
        hand=names[side+"Hand"]
        for name,index in names.items():
            if name.startswith(side+"Hand") and index!=hand:
                finger_curl[index]=rest[hand]@np.linalg.inv(idle[hand])@idle[index]@inverse[index]
    for tag, outfit in outfits:
        vertices,indices,uv=mesh_for(outfit, include_stowed_weapon=include_stowed_weapon)
        triangles=indices.reshape(-1,3)
        layer=uv[triangles[:,0],2]
        for mask,label in ((layer>1,"face"),(layer==1,"cloth")):
            bake_map(outfit,vertices,uv,triangles[mask],shader,output/f"{tag}-{label}.jpg")
        np.savez_compressed(output/f"{tag}.npz",vertices=vertices,triangles=triangles,uv=uv,
            bone_names=bone_names,bone_origins=rest[:,:3,3],finger_curl=finger_curl,
            parents=[parents.get(i,-1) for i in range(len(rest))])
        print(f"Exported {tag} ({outfit.variant})",flush=True)


if __name__=="__main__":
    export()
