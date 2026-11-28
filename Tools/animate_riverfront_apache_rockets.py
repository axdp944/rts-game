"""Standalone rocket ripple on the current Apache shell and approved rotor loop.

Display acceleration, short range and effects are authored for visual review.
The base model and earlier gun/ejection scenes are preserved.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import shutil

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Matrix,Vector

from animate_riverfront_apache import aim,linear_keys
from animate_riverfront_apache_gun import emission,empty,key_scale,smooth
from animate_riverfront_apache_gun_ejection import alpha_material
from apache_shell_revision import refresh_current_shell
from create_riverfront_apache import box,cylinder,material,mesh,uv

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"SourceAssets/Riverfront/Apache"
REVIEW=ROOT/"ReferenceArchive/Riverfront/Apache/rocket-review-01"
FRAMES=ROOT/"Intermediate/ApacheRockets01"
SCENE=ASSETS/"AH64_Apache_Rockets01.blend"
FPS=120
END=960
LENGTH=1.68
V0=14.0
ACCEL=60.0
GROUND=.065
SHOTS=((2.0,-1,0),(2.4,1,0),(2.8,-1,7),(3.2,1,7))
SAMPLES=(0,244,260,292,340,420,490)


def distance(age):return V0*age+.5*ACCEL*age*age


def time_for_distance(value):return (-V0+math.sqrt(V0*V0+2*ACCEL*value))/ACCEL


def attach(obj,parent):
    # Generated components use rocket-local coordinates, not world coordinates.
    obj.parent=parent
    obj.matrix_parent_inverse=Matrix.Identity(4)
    return obj


def sample_time(scene,time):
    frame=time*FPS
    scene.frame_set(math.floor(frame),subframe=frame%1)
    bpy.context.view_layer.update()


def puff(name,origin,birth,lifetime,mat,rng,radius,drift,alpha=.40,initial=.045,direction=None):
    obj=uv(name,origin,(1,1,1),mat)
    shape=Vector((rng.uniform(.8,1.2),rng.uniform(.8,1.2),rng.uniform(.75,1.05)))
    if direction is not None:
        shape.x*=3
        obj.rotation_euler=direction.to_track_quat("X","Z").to_euler()
    for frame in range(0,END+1,4):
        age=frame/FPS-birth
        u=max(0,min(1,age/lifetime))
        active=0<=age<lifetime
        size=(initial+radius*u) if active else .0001
        obj.location=origin+drift*max(0,age)
        obj.color=(1,1,1,alpha*(1-u)**1.25*min(1,age/.035) if active else 0)
        obj.keyframe_insert("location",frame=frame)
        obj.keyframe_insert("color",frame=frame)
        key_scale(obj,frame,shape*size)
    linear_keys(obj)
    return obj


def rocket(index,origin,direction,shot,travel,paint,dark,steel,hot,flame):
    root=empty(f"Rocket.{index:02d}")
    root.rotation_mode="QUATERNION"
    root.rotation_quaternion=direction.to_track_quat("X","Z")
    attach(cylinder(f"Rocket motor {index:02d}",(-LENGTH,0,0),(-.43,0,0),.032,paint,sides=16),root)
    attach(cylinder(f"Rocket warhead {index:02d}",(-.43,0,0),(-.14,0,0),.033,paint,sides=16),root)
    attach(cylinder(f"Rocket ogive {index:02d}",(-.14,0,0),(0,0,0),.033,steel,r2=.004,sides=16),root)
    attach(cylinder(f"Rocket nozzle {index:02d}",(-LENGTH-.015,0,0),(-LENGTH+.04,0,0),.023,dark,sides=12),root)
    for x in (-.47,-.39):
        attach(cylinder(f"Rocket identification band {index:02d}",(x,0,0),(x+.025,0,0),.034,steel,sides=16),root)
    fins=[]
    for j in range(3):
        # Small radial blades remain within the bore until the entire tail is clear.
        fin=empty(f"Rocket fin hinge {index:02d}.{j}",root,(-1.47,0,0))
        fin.rotation_euler.x=j*math.tau/3
        blade=mesh(f"Rocket unfolding fin {index:02d}.{j}",
            [(-.18,.030,0),(.10,.030,0),(.045,.093,0),(-.16,.093,0)],[(0,1,2,3)],steel)
        attach(blade,fin)
        mod=blade.modifiers.new("Thin fin skin","SOLIDIFY");mod.thickness=.004
        fins.append(blade)
    outer=attach(uv(f"Rocket exhaust flame {index:02d}",(-LENGTH-.24,0,0),(.30,.045,.045),flame),root)
    core=attach(uv(f"Rocket exhaust core {index:02d}",(-LENGTH-.12,0,0),(.17,.025,.025),hot),root)
    clear=time_for_distance(LENGTH+.08)
    for frame in range(0,END+1,2):
        age=frame/FPS-shot
        active=0<=age<travel
        root.location=origin+direction*distance(max(0,min(travel,age)))
        root.keyframe_insert("location",frame=frame)
        key_scale(root,frame,(1,)*3 if active else (.00001,)*3)
        deploy=.015+.985*smooth(clear,clear+.07,age)
        for fin in fins:
            key_scale(fin,frame,(1,deploy,1))
        glow=(.83+.17*math.sin(age*111+index)) if active and age>=clear else .00001
        key_scale(outer,frame,(glow,)*3)
        key_scale(core,frame,(glow,)*3)
    for obj in (root,*fins,outer,core):linear_keys(obj)
    return root,clear


def launch_flash(index,anchor,shot,hot,flame):
    flash=empty(f"Rocket launch flash {index:02d}",anchor,(.10,0,0))
    attach(uv(f"Rocket launch amber {index:02d}",(.06,0,0),(.18,.075,.075),flame),flash)
    attach(uv(f"Rocket launch hot {index:02d}",(.025,0,0),(.10,.035,.035),hot),flash)
    for frame in range(0,END+1):
        age=frame/FPS-shot
        strength=max(0,1-age/.065) if age>=0 else 0
        key_scale(flash,frame,(strength,)*3)
    linear_keys(flash)
    return flash


def impact(index,hit,time,smoke,earth,flash,rng):
    fire=uv(f"Rocket impact flash {index:02d}",hit+Vector((0,0,.25)),(.58,.58,.65),flash)
    for frame in range(0,END+1,2):
        age=frame/FPS-time
        active=0<=age<.18
        scale=(.25+4*age)*(1-age/.18) if active else .00001
        key_scale(fire,frame,(scale,)*3)
    linear_keys(fire)
    for j in range(10):
        angle=j*math.tau/10+rng.uniform(-.16,.16)
        drift=Vector((math.cos(angle)*rng.uniform(.7,1.3),math.sin(angle)*rng.uniform(.7,1.3),rng.uniform(.4,1.0)))
        puff(f"Rocket impact dust {index:02d}.{j:02d}",hit+Vector((0,0,.05)),time+j*.012,1.55,
             smoke,rng,rng.uniform(.75,1.2),drift,.57)
    for j in range(8):
        piece=uv(f"Rocket impact debris {index:02d}.{j:02d}",hit,(.035,.025,.025),earth)
        velocity=Vector((rng.uniform(-2.7,2.7),rng.uniform(-2.7,2.7),rng.uniform(2.0,3.5)))
        life=2*velocity.z/9.81
        for frame in range(0,END+1,4):
            age=frame/FPS-time
            active=0<=age<life
            a=max(0,min(age,life))
            piece.location=hit+velocity*a+Vector((0,0,-.5*9.81*a*a))
            piece.keyframe_insert("location",frame=frame)
            key_scale(piece,frame,(1,)*3 if active else (.00001,)*3)
        linear_keys(piece)


def build():
    bpy.ops.wm.open_mainfile(filepath=str(ASSETS/"AH64_Apache_Hover01.blend"))
    refresh_current_shell()
    scene=bpy.context.scene
    root=bpy.data.objects["AH64_Apache_ART_ROOT"]
    scene.frame_set(0)
    for frame in range(-5,END+6):
        time=frame/FPS
        attack=smooth(.5,1.6,time)*(1-smooth(4.5,6.3,time))
        root.rotation_euler.y=math.radians(8)*attack
        root.keyframe_insert("rotation_euler",index=1,frame=frame,group="Rocket attack attitude")
    linear_keys(root)
    holes=[(0,0)]+[(radius*math.cos(j*math.tau/n),radius*math.sin(j*math.tau/n))
                                 for radius,n in ((.102,6),(.205,12)) for j in range(n)]
    anchors={}
    for side,label in ((-1,"L"),(1,"R")):
        for i,(dy,dz) in enumerate(holes):
            anchor=empty(f"RocketPod_{label}_TUBE_{i:02d}",root,(.209,side*1.63+dy,1.56+dz))
            anchor.empty_display_type="ARROWS"
            anchor.empty_display_size=.10
            anchor["tube_index"]=i
            anchor["pod_side"]=label
            anchors[side,i]=anchor
    hot=emission("Rocket white hot exhaust",(1,.68,.27),10)
    flame=emission("Rocket orange exhaust",(1,.24,.025),5)
    impact_light=emission("Rocket brief impact fire",(1,.26,.035),5)
    smoke=alpha_material("Rocket trail light grey",(.39,.40,.38),rough=1,smoke=True)
    dust=alpha_material("Rocket impact grey brown dust",(.23,.19,.14),rough=1,smoke=True)
    for mat in (smoke,dust):mat.surface_render_method="BLENDED"
    paint=material("Rocket olive motor",(.11,.135,.075),.25,.58)
    dark=material("Rocket nozzle shadow",(.012,.014,.013),.3,.6)
    steel=material("Rocket dull warhead and fins",(.33,.34,.24),.4,.5)
    earth=material("Rocket target debris",(.11,.085,.052),rough=.98)
    rng=random.Random(7001)
    events=[]
    for i,(shot,side,tube) in enumerate(SHOTS):
        sample_time(scene,shot)
        anchor=anchors[side,tube]
        origin=anchor.matrix_world.translation.copy()
        direction=(anchor.matrix_world.to_quaternion()@Vector((1,0,0))).normalized()
        assert direction.z<-.07,direction
        length=(GROUND-origin.z)/direction.z
        hit=origin+direction*length
        travel=time_for_distance(length)
        body,clear=rocket(i,origin,direction,shot,travel,paint,dark,steel,hot,flame)
        launch_flash(i,anchor,shot,hot,flame)
        # Trail samples stay in world space after emission, rather than following the pod.
        age=clear+.015
        count=0
        while age<travel:
            position=origin+direction*(distance(age)-LENGTH)
            puff(f"Rocket trail {i:02d}.{count:02d}",position,shot+age,.82,smoke,rng,
                 rng.uniform(.18,.24),Vector((-.23,-.16,.26)),.29,initial=.12,direction=direction)
            age+=.012
            count+=1
        rear=root.matrix_world@Vector((-2.02,side*1.63,1.56))
        for j in range(4):
            puff(f"Rocket pod rear smoke {i:02d}.{j}",rear,shot+j*.035,.43,smoke,rng,.23,
                 -direction*(1.4+j*.20)+Vector((0,0,.12)),.36)
        impact(i,hit,shot+travel,dust,earth,impact_light,rng)
        events.append({"rocket":i+1,"pod":"L" if side<0 else "R","tube":tube,
            "anchor":anchor.name,"fire_seconds":shot,"impact_seconds":shot+travel,
            "origin_world_m":list(origin),"bore_world":list(direction),"impact_world_m":list(hit),
            "travel_seconds":travel,"travel_distance_m":length,"tail_clear_seconds":shot+clear,
            "trail_puffs":count})
    # Empty marked pad covers the impact group without suggesting a gameplay target.
    hits=[Vector(e["impact_world_m"]) for e in events]
    low=Vector((min(v.x for v in hits)-2,min(v.y for v in hits)-2,0))
    high=Vector((max(v.x for v in hits)+2,max(v.y for v in hits)+2,0))
    center=(low+high)/2
    ground=material("Rocket range target concrete",(.13,.145,.135),rough=.95)
    marking=material("Rocket range target markings",(.47,.40,.23),rough=.9)
    box("Rocket target pad",(center.x,center.y,.005),(high.x-low.x,high.y-low.y,.10),ground,.05)
    for name,position,power,size in (("Rocket range fill",(center.x,center.y,12),2600,14),
                                     ("Rocket flight-path fill",(15,5,12),1800,16)):
        data=bpy.data.lights.new(name,"AREA")
        data.energy=power
        data.shape="DISK"
        data.size=size
        data.color=(.78,.85,1)
        light=bpy.data.objects.new(name,data)
        scene.collection.objects.link(light)
        light.location=position
        aim(light,(position[0],position[1],0))
    for hit in hits:
        bpy.ops.mesh.primitive_torus_add(major_radius=.68,minor_radius=.018,major_segments=48,minor_segments=6,
                                      location=(hit.x,hit.y,.061))
        bpy.context.object.name="Rocket range aim ring"
        bpy.context.object.data.materials.append(marking)
    close=bpy.data.objects["Hover close camera"]
    close.name="Rocket launch close camera"
    close.location=(12,-19,10)
    close.data.ortho_scale=17.5
    aim(close,(2.0,0,4.2))
    tactical=bpy.data.objects["Hover tactical camera"]
    tactical.name="Rocket tactical camera"
    target=Vector((9,5,2.7))
    tactical.location=(28,-42,37)
    tactical.data.ortho_scale=54
    aim(tactical,target)
    scene.timeline_markers.clear()
    for t,label in ((0,"Hover"),(.5,"Nose down"),(2,"Alternating 4 rocket ripple"),(4.5,"Return to hover"),(8,"Loop seam")):
        scene.timeline_markers.new(label,frame=round(t*FPS))
    scene.render.resolution_x=1152
    scene.render.resolution_y=720
    scene.eevee.taa_render_samples=32
    scene.eevee.motion_blur_steps=4
    scene.render.use_motion_blur=True
    scene.render.motion_blur_shutter=2.5
    scene.camera=close
    scene.frame_set(0)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(SCENE))
    return scene,events,close,tactical


def verify(scene,events):
    assert len(events)==4
    assert [e["pod"] for e in events]==["L","R","L","R"]
    assert len({(e["pod"],e["tube"]) for e in events})==4
    assert len([o for o in scene.objects if o.name.startswith("RocketPod_")])==38
    scene.frame_set(0)
    bpy.context.view_layer.update()
    root=bpy.data.objects["AH64_Apache_ART_ROOT"]
    inverse=root.matrix_world.inverted()
    bores=[inverse@obj.matrix_world.translation for obj in scene.objects if obj.name.startswith("Rocket tube bore")]
    assert len(bores)==38
    for anchor in (o for o in scene.objects if o.name.startswith("RocketPod_")):
        assert min((anchor.location-bore).length for bore in bores)<.003
    errors=[]
    for i,event in enumerate(events):
        origin=Vector(event["origin_world_m"])
        hit=Vector(event["impact_world_m"])
        direction=Vector(event["bore_world"])
        assert event["impact_seconds"]>event["tail_clear_seconds"]>event["fire_seconds"]
        assert abs(hit.z-GROUND)<.00001
        assert (hit-origin).normalized().angle(direction)<.00001
        sample_time(scene,event["fire_seconds"])
        anchor=bpy.data.objects[event["anchor"]]
        assert (anchor.matrix_world.translation-origin).length<.00001
        sample_time(scene,event["fire_seconds"]+.30)
        actual=bpy.data.objects[f"Rocket.{i:02d}"].location
        expected=origin+direction*distance(.30)
        error=(actual-expected).length
        assert error<.003,error
        errors.append(error)
        camera=bpy.data.objects["Rocket tactical camera"]
        for point in (origin,hit):
            projected=world_to_camera_view(scene,camera,point)
            assert .02<projected.x<.98 and .02<projected.y<.98 and projected.z>0,projected
        sample_time(scene,event["fire_seconds"]+.04)
        assert bpy.data.objects[f"Rocket unfolding fin {i:02d}.0"].scale.y<.03
        sample_time(scene,event["tail_clear_seconds"]+.15)
        assert bpy.data.objects[f"Rocket unfolding fin {i:02d}.0"].scale.y>.99
    endpoint=[]
    for frame in (0,END):
        scene.frame_set(frame)
        endpoint.append(tuple(bpy.data.objects["FlightMotion_ROOT"].location)+
                        tuple(bpy.data.objects["FlightMotion_ROOT"].rotation_euler)+
                        tuple(bpy.data.objects["AH64_Apache_ART_ROOT"].rotation_euler))
        assert all(bpy.data.objects[f"Rocket.{i:02d}"].scale.x<.001 for i in range(4))
        assert all(o.color[3]<.001 for o in scene.objects if o.name.startswith(("Rocket trail ","Rocket impact dust ","Rocket pod rear smoke ")))
    assert max(abs(a-b) for a,b in zip(*endpoint))<.00001
    wheels=[o for o in scene.objects if o.name.startswith("Main landing wheel") and o.name.endswith(" tire")]
    clearance=100
    for frame in range(0,END+1,5):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        clearance=min(clearance,*(min((o.matrix_world@Vector(v)).z for v in o.bound_box) for o in wheels))
    assert len(wheels)==2 and clearance>1.4
    assert bpy.data.objects["AH64_Apache_ART_ROOT"]["apache_shell_revision"]==5
    record={"result":"PASS","duration_seconds":8,"source_fps":FPS,"video_fps":24,"shots":events,
        "source_base_revision":5,"initial_display_speed_m_s":V0,"display_acceleration_m_s2":ACCEL,
        "maximum_sampled_path_error_m":max(errors),"minimum_main_tire_clearance_m":clearance,
        "checks":["38 origins match actual pod bore geometry","4 unique alternating tube launches","world-space bore aligned flight",
                  "positive flight time before impacts","fins stay folded until tail clears pod",
                  "fins deploy after exit","launches and impacts inside tactical camera","clean effect endpoints","hover loop seam","landing gear clearance"],
        "limits":"Short review range, slowed accelerating display rockets and authored effects; no ballistics or gameplay.",
        "base_blend_sha256":hashlib.sha256((ASSETS/"AH64_Apache.blend").read_bytes()).hexdigest(),
        "animated_scene_sha256":hashlib.sha256(SCENE.read_bytes()).hexdigest()}
    (REVIEW/"rocket-verification.json").write_text(json.dumps(record,indent=2)+"\n",encoding="utf-8")
    scene.frame_set(0)
    print("Rocket event, path, fin deployment and loop verification passed",flush=True)


def render_details(scene):
    """Underside review angle makes the near tube and deployed fins inspectable."""
    data=bpy.data.cameras.new("Rocket tube detail camera")
    camera=bpy.data.objects.new("Rocket tube detail camera",data)
    scene.collection.objects.link(camera)
    camera.parent=bpy.data.objects["AH64_Apache_ART_ROOT"]
    camera.location=(4.8,-7,.5)
    data.type="ORTHO"
    data.ortho_scale=7
    aim(camera,(1.8,-1.63,1.56))
    scene.camera=camera
    scene.render.use_motion_blur=False
    scene.eevee.taa_render_samples=64
    for frame in (244,260):
        scene.frame_set(frame)
        scene.render.filepath=str(REVIEW/f"apache-rockets-detail-{frame:03d}.png")
        bpy.ops.render.render(write_still=True)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--samples",action="store_true")
    parser.add_argument("--render-existing",action="store_true")
    parser.add_argument("--detail-only",action="store_true")
    args=parser.parse_args()
    REVIEW.mkdir(parents=True,exist_ok=True)
    if args.render_existing or args.detail_only:
        bpy.ops.wm.open_mainfile(filepath=str(SCENE))
        scene=bpy.context.scene
        close=bpy.data.objects["Rocket launch close camera"]
        tactical=bpy.data.objects["Rocket tactical camera"]
        record=json.loads((REVIEW/"rocket-verification.json").read_text())
        assert hashlib.sha256(SCENE.read_bytes()).hexdigest()==record["animated_scene_sha256"]
        verify(scene,record["shots"])
    else:
        scene,events,close,tactical=build()
        verify(scene,events)
    if args.detail_only:
        render_details(scene)
        return
    frames=SAMPLES if args.samples else range(0,END,5)
    for view,camera in (("close",close),("tactical",tactical)):
        scene.camera=camera
        folder=FRAMES/view
        folder.mkdir(parents=True,exist_ok=True)
        for i,frame in enumerate(frames):
            scene.frame_set(frame)
            scene.render.filepath=str(folder/f"frame-{frame//5:04d}.png")
            bpy.ops.render.render(write_still=True)
            if frame in SAMPLES:
                shutil.copy2(scene.render.filepath,REVIEW/f"apache-rockets-{view}-{frame:03d}.png")
            if i%24==0:print(f"Rockets {view}: {i+1}/{len(frames)}",flush=True)
    print("Rocket review renders complete",flush=True)


if __name__=="__main__":main()
