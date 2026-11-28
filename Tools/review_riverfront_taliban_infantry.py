"""Assemble and render three Afghan OPFOR wardrobe studies on the Riverfront preview rig."""
from pathlib import Path
from dataclasses import dataclass
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Intermediate/RiverfrontRiflemanStudio"))

import numpy as np
from math import sin, cos, pi
import render as studio
from figure2 import assemble, data, names, normalize, people, pos, short, world
from rig import Model, paint
from PIL import Image, ImageDraw, ImageFont

OUT = ROOT / "ReferenceArchive/Riverfront/Taliban-infantry/reviews/portrait-revision"

@dataclass(frozen=True)
class Outfit:
    label: str
    description: str
    variant: str
    head: int
    shirt: str
    trousers: str
    wrap: str
    rig: str
    beard: float

OUTFITS = (
    Outfit("Wrapped turban", "Slate tunic / olive canvas rig", "turban", 10, "525b5e", "484c49", "252527", "60644a", 1.0),
    Outfit("Wool pakol", "Woodland jacket / plain trousers", "pakol", 3, "817c54", "72705b", "665040", "8d7b59", .77),
    Outfit("Desert scarf", "Desert camouflage / brown canvas rig", "scarf", 5, "bca288", "b8a186", "80614a", "74604b", .18),
)

def surface(mesh, shape, color, rows=30, columns=80, descending=False):
    grid = []
    for u in np.linspace(0, 1, rows):
        row = []
        for a in np.linspace(0, 2*pi, columns+1):
            p = shape(a,u)
            along = shape(a+.002,u)-shape(a-.002,u)
            up = shape(a,min(1,u+.002))-shape(a,max(0,u-.002))
            n = normalize(np.cross(along,up))
            row.append(mesh.vertex(p,-n if descending else n,color))
        grid.append(row)
    mesh.grid(grid)

def crown(outfit):
    mesh = Model()
    cloth = paint(outfit.wrap, .96)
    if outfit.variant=="pakol":
        # Soft flattened crown over a rolled brim with slight asymmetry.
        def shape(a,u):
            rs=np.interp(u,[0,.12,.25,.40,.57,.72,.86,1],[.92,1.02,1.04,1.0,1.10,1.16,.88,.002])
            rs*=1+.025*sin(5*a+u*3)+.015*sin(11*a)
            return np.array([-.005+.116*rs*cos(a), .105*rs*sin(a),
                             .003+.091*u+.006*sin(a+.8)*sin(pi*u)])
    elif outfit.variant=="turban":
        # Overlapping diagonal turns wrapping over one another at the front.
        def shape(a,u):
            flare=np.interp(u,[0,.26,.58,.78,.90,1],[.83,1.05,1.12,1.03,.79,.002])
            twist=2*pi*(5.8*u+.33*sin(a+.6)*sin(pi*u)+.19*cos(2*a-2*u))
            pleats=(.007*cos(twist)+.002*cos(2*twist))*sin(pi*u)**.35
            radius=flare+8*pleats+.025*sin(7*a+u*9)
            return np.array([-.008+.116*radius*cos(a),.113*radius*sin(a)+.018*u,
                             .128*u+.015*sin(a-.8)*(1-u)+.006*cos(a*2)*sin(pi*u)])
    else:
        # Close head wrap with a separate band and face cloth below it.
        def shape(a,u):
            size=np.interp(u,[0,.22,.55,.76,.92,1],[.92,.99,1,.87,.59,.002])
            size+=.018*sin(11*a+u*14)*sin(pi*u)
            return np.array([-.008+.113*size*cos(a),.102*size*sin(a),
                             -.006+.099*u+.007*cos(a)*(1-u)])
    surface(mesh,shape,cloth,50,100)
    if outfit.variant=="scarf":
        def band(a,u):
            wobble=.007*sin(a+1.1)+.003*cos(3*a)
            return np.array([-.005+.109*cos(a),.103*sin(a),-.004+.015*u+wobble])
        surface(mesh,band,paint("964b32",.91),6)
    return mesh

def scarf(outfit):
    """Return the scarf mesh and its lengthwise textile coordinates."""
    mesh = Model()
    uv = []
    cloth = paint(outfit.wrap, .955)
    seam = paint("957458", .951)

    def wrap(a, t):
        # One sheet spans the bridge of the nose, slopes over each cheek, and
        # falls toward the collar. Larger diagonal folds run into the side tuck.
        front = max(0, cos(a))
        top = -.077 + .039*front**3 + .010*sin(a+.25)
        drop = .068 + .048*front + .027*sin(a+.60)
        z = top - drop*t + t*.010*sin(3*a-1)
        fold_phase = 2*pi*(2.1*t + .38*sin(a-.4) + .14*sin(2*a+3*t))
        tension = sin(pi*t)**.8
        folds = tension*(.0055*cos(fold_phase) + .0021*cos(2*fold_phase+.6))
        forward = .100 + (.041-.021*t)*front**2 + .007*t + folds
        lateral = .089 + .018*t + folds + .004*cos(a*2)
        return np.array([.006+forward*cos(a), lateral*sin(a), z])

    def panel(shape, color, cols, rows, reverse=False, uv_offset=0):
        grid = []
        for t in np.linspace(0, 1, rows):
            row=[]
            for u in np.linspace(0, 1, cols):
                along = shape(u+.001,t)-shape(u-.001,t)
                down = shape(u,min(1,t+.001))-shape(u,max(0,t-.001))
                normal = normalize(np.cross(down,along))
                row.append(mesh.vertex(shape(u,t), -normal if reverse else normal, color))
                uv.append((u+uv_offset,t,-1.))
            grid.append(row)
        mesh.grid(grid)

    panel(lambda u,t: wrap((u-.5)*2*pi,t), cloth, 121, 44)

    # Narrow turned edges catch light and give the sheet visible thickness.
    for edge,direction in ((0,1),(1,-1)):
        def hem(u,t):
            angle=(u-.5)*2*pi
            point=wrap(angle,edge+direction*.045*t)
            point += .0014*sin(pi*t)*np.array([cos(angle),sin(angle),0])
            return point
        panel(hem,seam,121,6,reverse=direction<0)

    # The free end shares the location and grain of the left side tuck.
    # Its scalloped edge and longitudinal creases flatten across the vest.
    def drape(u,t):
        # Start inside the side fold and flare only after the cloth clears it.
        tip=(u-.5)*(.055+.043*t)
        fold=.008*sin(4*pi*u+3.1*t)+.003*sin(7*pi*u-5*t)
        tucked=wrap(.76+.54*u,.47+.16*u)-[.006,.006,0]
        end=np.array([.157+fold,.070+tip,-.335+.031*u+.008*sin(5*pi*u)])
        arc=np.array([.037,.012,.014])*sin(pi*t)
        return (1-t)*tucked+t*end+arc
    panel(drape,cloth,40,38,uv_offset=1)
    return mesh, np.asarray(uv)

def tunic(outfit):
    mesh=Model()
    def shape(a,u):
        # Uneven vertical creases run from the fitted waist toward the hem.
        wave=(.006*sin(9*a+.8*u)+.005*sin(14*a+3*u)+.003*sin(21*a-4*u))*(1-.48*u)
        radius=.227-.079*u+wave
        return np.array([.016+radius*cos(a),(.199-.027*u+wave)*sin(a),
                         .735+.41*u+.013*sin(5*a+.7)*(1-u)**4])
    cloth=paint(outfit.shirt,.969)
    surface(mesh,shape,cloth,25)
    surface(mesh,lambda a,u:shape(a,.025*u)+[.0015*cos(a),.0015*sin(a),0],paint("424a4a",.95),4)
    return mesh

def canvas_rig():
    mesh=Model()
    canvas=paint("676949",.94)
    tape=paint("555840",.93)
    seam=paint("858266",.91)
    # Coordinates are relative to the upper spine. The flat rig hangs below the
    # collar, leaving the tunic placket and shoulder cloth visible.
    mesh.box((.099,0,-.130),(.029,.272,.146),.013,canvas,-8)
    for side in (-1,1):
        path=[(.103,side*.104,-.089),(.098,side*.099,.003),(.057,side*.098,.086),
              (-.029,side*.106,.114),(-.096,side*.107,.055),(-.122,side*.117,-.081)]
        for a,b in zip(path,path[1:]):
            axis=np.array(b)-a
            normal=normalize(np.cross(axis,[0,1,0]))
            ids=[]
            for point in (a,b):
                for offset in (-.014,.014):
                    ids.append(mesh.vertex(np.array(point)+[0,offset,0], normal,tape))
            mesh.tri(ids[0],ids[1],ids[2])
            mesh.tri(ids[1],ids[3],ids[2])
        mesh.box((.113,side*.105,-.081),(.016,.041,.027),.003,seam,-8)
    for y in (-.089,0,.089):
        mesh.box((.133,y,-.127),(.057,.082,.127),.01,canvas,-8)
        mesh.box((.154,y,-.086),(.025,.080,.044),.006,tape,-8)
        mesh.box((.168,y,-.100),(.009,.021,.028),.003,seam)
    for i,(x,y,z) in enumerate(mesh.positions):
        # Give the front panel and shoulder straps clearance over the shirt.
        depth=.068*np.clip(x/.10,0,1)
        mesh.positions[i]=(x+depth,y,z)
    return mesh

def mesh_for(outfit, *, include_stowed_weapon=True):
    parts={}
    vertices, indices, uv=assemble(outfit.head,parts)
    triangles=indices.reshape(-1,3)
    layers=uv[triangles[:,0],2]
    head_bone=names['Head']
    before_pack=np.arange(len(triangles))*3<parts['pack_start']
    # Keep the skinned human, and the fitted carrier with its original skin weights.
    use=(layers>0) | (before_pack & (vertices[triangles[:,0],10]!=head_bone) & (layers==0))
    if outfit.variant=="turban":
        use &= layers>0
    if outfit.variant=="pakol" and include_stowed_weapon:
        use |= np.arange(len(triangles))*3>=parts["pack_end"]
    triangles=triangles[use]
    p=vertices[:,:3]
    body=uv[:,2]==1
    hands=body & (np.abs(p[:,0])>.68)
    legs=body & (p[:,1]<1.025)
    boots=legs & (p[:,1]<.165)
    sleeve=body & (np.abs(p[:,0])>.245) & ~hands
    tint=vertices[:,6:10]

    tint[body]=paint(outfit.shirt,.969)
    tint[legs]=paint(outfit.trousers,.969)
    tint[boots]=paint("4b423a",.926)
    tint[hands]=[.94,.89,.78,.74]
    if outfit.variant=="pakol":
        tint[body & ~legs & ~hands,3]=.983
    if outfit.variant=="scarf":
        tint[body & ~boots & ~hands,3]=.979

    # Loosen the sleeves and trousers while maintaining the original joints.
    p[sleeve,2]+=(p[sleeve,2]-.056)*.075
    leg_room=legs & ~boots
    p[leg_room,0]+=(p[leg_room,0]-.101*np.sign(p[leg_room,0]))*.16
    p[leg_room,2]*=1.10
    if outfit.variant=="turban":
        # The blouse and trouser fly sit beneath the new tunic. Suppress the
        # old cargo-pocket volume in the overlap so it stays inside the cloth.
        tucked=body & (p[:,1]>.68) & (p[:,1]<1.20) & (np.abs(p[:,0])<.27)
        fade=np.clip((p[tucked,1]-.68)/.10,0,1)*np.clip((1.20-p[tucked,1])/.085,0,1)
        hip=p[tucked,1]>.99
        pelvis_center=np.where(hip,0.,.088*np.sign(p[tucked,0]))
        p[tucked,0]=pelvis_center+(p[tucked,0]-pelvis_center)*(1-.43*fade)
        p[tucked,2]=.028+(p[tucked,2]-.028)*(1-.41*fade)
    face=uv[:,2]>1
    if outfit.variant=="turban":
        chin=face & (p[:,1]<1.609) & (p[:,1]>1.558) & (p[:,2]<-.035)
        grow=np.clip((1.610-p[chin,1])/.030,0,1)*np.clip((-.035-p[chin,2])/.034,0,1)
        p[chin,1]-=.021*grow
        p[chin,2]-=.009*grow
    if outfit.variant=="pakol":
        # Build volume under the beard while leaving the lips and nose intact.
        jaw=face & (p[:,1]<1.638) & (p[:,1]>1.54) & (p[:,2]<-.006)
        x,y,z=p[jaw].T
        side=np.clip((abs(x)-.017)/.032,0,1)
        below_lip=np.clip((1.608-y)/.030,0,1)
        weight=np.maximum(side*.85,below_lip)*np.clip((-.010-z)/.053,0,1)
        weight*=np.clip((y-1.54)/.025,0,1)*np.clip((1.638-y)/.020,0,1)
        p[jaw,0]+=np.sign(x)*.011*weight
        p[jaw,1]-=.013*weight
        p[jaw,2]-=.007*weight
    skin_tint = {
        "turban": [1,.95,.89],
        "pakol": [.98,.93,.87],
        "scarf": [.78,.76,.67],
    }[outfit.variant]
    tint[face,:3]=skin_tint
    if outfit.variant=="scarf":
        tint[hands,:3]*=skin_tint

    kit=(uv[:,2]==0)&(vertices[:,10]!=head_bone)
    kit[indices[parts["pack_end"]:]]=False
    tone=np.array(paint(outfit.rig,.88))
    factor=np.clip(tint[kit,:3].mean(1)/.135,.53,1.5)
    tint[kit,:3]=tone[:3]*factor[:,None]
    center=np.array([0,1.722,(p[face & (p[:,1]>1.742),2].min()+p[face & (p[:,1]>1.742),2].max())/2])
    new_indices=[triangles.ravel()]
    new_points=[vertices]
    new_uv=[uv]

    def add(mesh,anchor,bone,axis=world,hem=False):
        shape=np.asarray(mesh.positions)@axis.T+anchor
        normal=normalize(np.asarray(mesh.normals)@axis.T)
        joint=np.tile([names[bone], names[bone],0.],(len(shape),1))
        if hem:
            joint[:,1]=np.where(shape[:,0]<0,names['LeftUpLeg'],names['RightUpLeg'])
            joint[:,2]=np.clip((1.13-shape[:,1])/.42,0,.82)
            joint[:,2]*=.55+.45*np.clip(abs(shape[:,0])/.085,0,1)
        new_indices.append(np.asarray(mesh.indices)+sum(len(v) for v in new_points))
        new_points.append(np.column_stack((shape,normal,mesh.colors,joint)))
        new_uv.append(np.zeros((len(shape),3)))

    add(crown(outfit),center,'Head')
    if outfit.variant=="scarf":
        wrap, weave_uv=scarf(outfit)
        add(wrap,center,'Head')
        new_uv[-1]=weave_uv
        loose=new_points[-1]
        loose[:,11]=names['Spine2']
        loose[:,12]=np.clip((1.568-loose[:,1])/.16,0,.92)
    if outfit.variant=="turban":
        add(canvas_rig(),pos('Spine2'),'Spine2')
        tail=Model()
        def trailing(a,u):
            folds=.004*cos(a*4+u*6)
            return np.array([-.090-(.036+.020*u)*cos(a)-.095*u,
                             .066+(.024+folds)*sin(a)+.053*u,
                             .037-.363*u+.009*sin(3*a)*u])
        surface(tail,trailing,paint(outfit.wrap,.96),28,40,descending=True)
        # The free end settles against the shoulder while the top follows the head.
        add(tail,center,'Head')
        shape=new_points[-1]
        shape[:,11]=names['Spine2']
        shape[:,12]=np.clip((1.64-shape[:,1])/.21,0,.9)
        add(tunic(outfit),np.zeros(3),'Hips',hem=True)
    if outfit.variant=="pakol":
        locks=Model()
        for sign in (-1,1):
            for idx in range(8):
                def hair(a,u):
                    bend=sin(pi*u)
                    x=.043-.087*u-.006*idx-.018*bend
                    y=sign*(.071+.022*bend+.002*idx)
                    z=.014-.166*u+.007*cos(idx)
                    x+=.008*sin(8*u+idx)+.003*sin(25*u+idx)
                    taper=max(.06,sin(pi*u)**.42)
                    return np.array([x+.013*taper*cos(a),y+.006*taper*sin(a),z])
                surface(locks,hair,paint(("35291f","3b3027","2c231f")[idx%3],.765),22,14,descending=True)
        add(locks,center,'Head')
    return (np.concatenate(new_points).astype('f4'),np.concatenate(new_indices).astype('u4'),
            np.concatenate(new_uv).astype('f4'))

def make_shader(shader_context=None):
    source=(studio.HERE/"render.py").read_text(encoding="utf-8")
    begin=source.index("body=ctx.program")
    end=source.index("floor=ctx.program",begin)
    code=source[begin:end]
    code=code.replace("uniform int rank;", "uniform int rank;uniform float beard;uniform float joinedBeard;")
    start=code.index(" if(texcoord.z<1.5){float g")
    end=code.index("if(texcoord.z>1.5 && whiskers",start)
    code=code[:start]+'''
 if(texcoord.z<1.5 && tint.a>.95){
   float g=dot(tex,vec3(.27,.58,.15));
   base*=.73+.35*g;
 } else {
   base*=pow(tex,vec3(2.2));
 }
}
vec3 cloth=ref*vec3(36.,30.,32.);
float pattern=.75*textile(cloth*.46)+.25*textile(cloth*1.33);
float flecks=textile(cloth*1.65+2.0);
if(abs(tint.a-.983)<.0004){
 vec3 camo=mix(vec3(.23,.18,.11),vec3(.105,.147,.073),smoothstep(.40,.43,pattern));
 camo=mix(camo,vec3(.052,.053,.038),smoothstep(.60,.63,pattern));
 base*=camo*3.1+vec3(.12);
}
if(abs(tint.a-.979)<.0004){
 float speck=textile(floor(ref*191.)*.11+cloth);
 base*=.72+.40*smoothstep(.31,.40,speck)+.55*smoothstep(.57,.63,flecks);
}
if(abs(tint.a-.765)<.0004){
 base*=.68+.44*textile(vec3(ref.x*870.+ref.y*220.,ref.y*100.,ref.z*763.));
}
if(texcoord.z>1.5 && beard>.01){
 vec3 d=ref-lip;
 float side=abs(d.x);
 float strand=textile(vec3(d.x*790.+d.y*360.,d.y*124.,d.z*110.));
 float cheek=-.014+.041*smoothstep(.026,.078,side);
 float mouth=1.-(1.-smoothstep(.019,.032,side))*smoothstep(-.018,-.007,d.y);
 float coverage=(1.-smoothstep(cheek-.005,cheek+.004,d.y+(strand-.5)*.006))
    * (1.-smoothstep(.048,.095,d.z)) * smoothstep(-.115,-.062,d.y) * mouth;
 vec3 hair=vec3(.022,.016,.012)*(.58+1.35*strand);
 base=mix(base,hair,coverage*beard);
}
if(texcoord.z<-.5){
 vec2 uv=texcoord.xy;
 // Interlaced yarn and a restrained woven check. Resolve the yarn only
 // when the camera is near enough to sample it without flicker.
 vec2 repeat=vec2(uv.x*44.,uv.y*14.);
 vec2 block=abs(fract(repeat*.16)-.5);
 float check=mix(.81,1.13,smoothstep(.18,.27,block.x)*smoothstep(.19,.28,block.y));
 float yarn=sin(repeat.x*16.)*cos(repeat.y*16.);
 float detail=1.-smoothstep(.17,.44,max(fwidth(repeat.x),fwidth(repeat.y)));
 float weather=textile(ref*vec3(65.,95.,80.));
 base=tint.rgb*(check+.105*yarn*detail+.13*(weather-.5));
}
if(texcoord.z>1.5 && joinedBeard>.5){
 vec3 d=ref-lip;
 float width=abs(d.x);
 float s=textile(vec3(d.x*1100.+d.y*185.,d.y*127.,d.z*213.));
 float hairline=(s-.5)*.0075;
 float irregular=(textile(vec3(d.x*570.,d.y*620.,d.z*290.))-.5)*.0035;
 // Blend the upper lip into the corners, with a sloping cheek line and
 // an opening sized around the lips themselves.
 float line=.003+.011*smoothstep(.014,.045,width)
             +.028*smoothstep(.046,.076,width)*smoothstep(.015,.067,d.z);
 float lower=-.100-.065*(joinedBeard-1.)+.045*smoothstep(.035,.080,width);
 float lipOpening=(1.-smoothstep(.021,.033,width))
      *smoothstep(-.026,-.017,d.y)*(1.-smoothstep(-.008,-.002,d.y))
      *(1.-smoothstep(.003,.024,d.z));
 float mask=(1.-smoothstep(line-.006,line+.009,d.y+hairline+irregular))
     *smoothstep(lower-.009,lower+.017,d.y+hairline)
     *(1.-smoothstep(.056,.092,d.z))*(1.-lipOpening*.98);
 vec3 hair=mix(vec3(.016,.009,.006),vec3(.035,.022,.014),s*s);
 base=mix(base,hair,mask*.97);
}
'''+code[end:]
    # Keep the legacy rank uniform active for the shared renderer.
    code=code.replace('vec3 base=tint.rgb*(.95+.10*grain);','vec3 base=tint.rgb*(.95+.10*grain+float(rank)*.0001);')
    ns=dict(ctx=studio.ctx if shader_context is None else shader_context,skin=studio.skin)
    exec(code,ns)
    return ns['body']

def select(outfit, meshes):
    (v,i,uv)=meshes[outfit]
    studio.vb.release();studio.ib.release();studio.uvbuf.release()
    studio.bs.release();studio.ss.release()
    studio.vb=studio.ctx.buffer(v.tobytes())
    studio.ib=studio.ctx.buffer(i.tobytes())
    studio.uvbuf=studio.ctx.buffer(uv.tobytes())
    studio.bs=studio.ctx.vertex_array(studio.body,[(studio.vb,'3f 3f 4f 3f','point','normal','color','weights'),
                                                  (studio.uvbuf,'3f','materialuv')],studio.ib)
    studio.ss=studio.ctx.vertex_array(studio.shd,[(studio.vb,'3f 28x 3f','point','weights')],studio.ib)
    studio.select_grooming(outfit.head)
    joined = outfit.variant in ("turban", "pakol")
    studio.body['beard'].value=0. if joined else outfit.beard
    studio.body['joinedBeard'].value=(1.4 if outfit.variant=="turban" else 1.) if joined else 0.
    studio.body['whiskers'].value=(0. if joined else .031,.008,.004,float(outfit.head))
    studio.body['hairTone'].value=(.023,.015,.010)
    studio.body['albedo'].value=1
    studio.body['rank'].value=0
    studio.texture.use(1)

def typeface(size):
    return ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',size)

def sheet(meshes, portrait):
    w,h=1600,960
    image=Image.new('RGB',(w,h),'#172024')
    d=ImageDraw.Draw(image)
    d.text((38,20),"RIVERFRONT  /  OPFOR CHARACTER STUDY",font=typeface(19),fill='#d0ae74')
    title="Face and headwear" if portrait else "Afghan infantry wardrobe"
    d.text((36,53),title,font=typeface(42),fill='#f1eee4')
    for index,outfit in enumerate(OUTFITS):
        select(outfit,meshes)
        x=38+index*512
        angle=(-24,16,-14)[index]
        if portrait:
            image.paste(studio.render(500,670,angle,*studio.state('Idle',.36),portrait=True),(x,160))
        else:
            image.paste(studio.render(500,742,angle,*studio.state('Idle',.36),hero=True),(x,126))
        d.text((x,881),outfit.label,font=typeface(25),fill='#f1eee4')
        d.text((x,915),outfit.description,font=typeface(19),fill='#a5b1ad')
    image.save(OUT/('headwear.png' if portrait else 'lineup.png'))

def movie(meshes):
    w,h=1440,900
    fps=30
    path=OUT/'wardrobe-motion.mp4'
    command=[studio.imageio_ffmpeg.get_ffmpeg_exe(),'-hide_banner','-loglevel','error','-y',
             '-f','rawvideo','-pixel_format','rgb24','-video_size',f'{w}x{h}',
             '-framerate',str(fps),'-i','-','-an','-c:v','libx264','-preset','fast','-crf','18',
             '-pix_fmt','yuv420p','-movflags','+faststart',str(path)]
    with studio.subprocess.Popen(command,stdin=studio.subprocess.PIPE) as process:
        for outfit in OUTFITS:
            select(outfit, meshes)
            for frame in range(180):
                t=frame/fps
                walking=t>=3.8
                clip='Walk' if walking else 'Idle'
                angle=-32+360*t/3.8 if not walking else -40+28*(t-3.8)
                image=Image.new('RGB',(w,h),'#172024')
                d=ImageDraw.Draw(image)
                d.text((37,23),outfit.label,font=typeface(32),fill='#f1eee4')
                d.text((38,70),outfit.description,font=typeface(18),fill='#a5b1ad')
                full=studio.render(825,750,angle,*studio.state(clip,t),hero=True)
                image.paste(full,(38,111))
                close=studio.render(523,617,angle,*studio.state(clip,t),portrait=True)
                image.paste(close,(879,111))
                d.text((880,756),'Walking' if walking else 'Standing turntable',
                       font=typeface(23),fill='#a5b1ad')
                process.stdin.write(image.tobytes())
            print('Finished',outfit.label,flush=True)
        process.stdin.close()
        if process.wait()!=0:
            raise RuntimeError('Could not encode the wardrobe review')


if __name__=='__main__':
    OUT.mkdir(parents=True,exist_ok=True)
    meshes={outfit:mesh_for(outfit) for outfit in OUTFITS}
    studio.body=make_shader()
    sheet(meshes,False)
    sheet(meshes,True)
    if '--movie' in sys.argv:
        movie(meshes)
