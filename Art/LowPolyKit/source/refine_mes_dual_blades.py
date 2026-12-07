"""Two handed blade choreography with planted feet and distinct attack beats."""
import bpy
import json
import math
from pathlib import Path
from mathutils import Vector,Quaternion

ROOT=Path(__file__).resolve().parents[1]
grip_code=(ROOT/'source'/'fit_yokai_grip_poses.py').read_text(encoding='utf-8')
exec(grip_code[:grip_code.index('NAMES =')])
ROOT=Path(ROOT)
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Soryeong_Mes_Animated.blend'))
scene=bpy.context.scene
rig=bpy.data.objects['RIG_Mes_Wielder']
for track in rig.animation_data.nla_tracks:track.mute=True
right_guard=((.27,-.23,.91),(.50,-.82,.27))
left_guard= ((-.27,-.19,1.00),(-.45,-.80,.33))

# Each beat supplies the wrist position and blade direction for both hands.
PRIMARY=[
    (0, right_guard,left_guard,0,0),
    (.18,((.34,-.06,1.26),(.34,.05,.94)),((-.26,-.24,.99),(-.35,-.89,.29)),.32,.25),
    (.34,((-.075,-.35,.89),(-.86,-.40,-.31)),((-.33,-.03,1.17),(-.72,.10,.69)),-.35,.82),
    (.47,((.28,-.12,.85),(.65,-.43,-.62)),((-.36,.0,1.20),(-.72,.13,.68)),-.31,1),
    (.64,((.30,-.19,.94),(.65,-.68,.32)),((.075,-.345,1.02),(.84,-.45,.30)),.33,1),
    (.80,((.28,-.22,.94),(.57,-.74,.34)),((-.22,-.23,1.05),(-.34,-.86,.38)),.10,.7),
    (1,right_guard,left_guard,0,0),
]
SECONDARY=[
    (0,right_guard,left_guard,0,0),
    (.26,((.34,-.045,1.25),(.75,-.20,.63)),((-.34,-.08,1.23),(-.75,-.20,.63)),.17,.45),
    (.46,((.04,-.35,.91),(-.83,-.50,-.24)),((-.04,-.27,1.09),(.81,-.52,.26)),-.22,1),
    (.60,((.29,-.24,.81),(.64,-.42,-.64)),((-.29,-.22,.89),(-.65,-.49,-.58)),-.12,1),
    (.76,((.32,-.20,1.07),(.54,-.58,.61)),((-.30,-.19,1.11),(-.59,-.57,.57)),.29,.8),
    (1,right_guard,left_guard,0,0),
]


def blend_pose(keys,t):
    for a,b in zip(keys,keys[1:]):
        if t<=b[0]:
            u=(t-a[0])/(b[0]-a[0]);u=u*u*(3-2*u)
            hands=[]
            for side in (1,2):
                position=Vector(a[side][0]).lerp(Vector(b[side][0]),u)
                direction=Vector(a[side][1]).lerp(Vector(b[side][1]),u).normalized()
                hands.append((position,direction))
            return hands,a[3]*(1-u)+b[3]*u,a[4]*(1-u)+b[4]*u
    return [right_guard,left_guard],0,0


def body_pose(t,keys):
    reset(rig)
    hands,yaw,step=blend_pose(keys,t)
    translate_root(rig,(.022*math.sin(math.tau*t),-.037*step,-.035*step))
    rotate(rig,'pelvis',z=yaw*.31,x=.035*step)
    rotate(rig,'spine',z=yaw*.51,x=.055*step)
    rotate(rig,'chest',z=yaw*.29)
    rotate(rig,'head',z=-yaw*.66,x=-.035*step)
    bpy.context.view_layer.update()
    # Left foot plants ahead of the lead slash. Both feet return before the loop.
    lift=.043*math.sin(math.pi*min(1,t/.27))**2 if t<.27 else (
        .025*math.sin(math.pi*(t-.8)/.2)**2 if t>.8 else 0)
    errors=[]
    for side,sign in [('L',-1),('R',1)]:
        target=rig.data.bones['foot.'+side].head_local.copy()
        target.y+=-.115*step if side=='L' else .025*step
        target.x+=sign*.019*step
        if side=='L':target.z+=lift
        errors.append(ik(rig,'thigh.'+side,'shin.'+side,'foot.'+side,target,(0,-1,0)))
        global_rotation(rig,'foot.'+side,
                        Quaternion((0,0,1),yaw*.26+sign*.04*step) @
                        rig.data.bones['foot.'+side].matrix_local.to_quaternion())
    for side,(position,direction) in zip(['R','L'],hands):
        errors.append(place_arm(rig,side,position,forward_frame(direction)))
    return max(errors)


report=[]
for clip,keys,last,events in [
    ('Mes_Ready',[(0,right_guard,left_guard,0,0),(1,right_guard,left_guard,0,0)],61,[]),
    ('Mes_AttackPrimary',PRIMARY,43,[('right_slash',.34),('left_slash',.64)]),
    ('Mes_AttackSecondary',SECONDARY,55,[('cross_cut',.46),('opening_cut',.76)])]:
    rig.animation_data.action=None
    for track in list(rig.animation_data.nla_tracks):
        if track.name==clip:rig.animation_data.nla_tracks.remove(track)
    prior=bpy.data.actions.get(clip)
    if prior:bpy.data.actions.remove(prior)
    act=bpy.data.actions.new(clip);act.use_fake_user=True
    rig.animation_data.action=act
    errors=[]
    for frame in range(1,last+1):
        scene.frame_set(frame)
        errors.append(body_pose((frame-1)/(last-1),keys))
        for bone in rig.pose.bones:
            bone.keyframe_insert('rotation_quaternion',frame=frame,group=bone.name)
            bone.keyframe_insert('location',frame=frame,group=bone.name)
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:key.interpolation='LINEAR'
    for name,t in events:act.pose_markers.new(name).frame=1+round(t*(last-1))
    rig.animation_data.action=None
    track=rig.animation_data.nla_tracks.new();track.name=clip
    track.strips.new(clip,1,act);track.mute=True
    report.append(dict(family_index=4,clip=clip,frames=last,max_reach_error_m=max(errors),
                       events=[dict(event=n,frame=1+round(t*(last-1))) for n,t in events]))
    assert max(errors)<.015,(clip,max(errors))
objects=[obj for obj in bpy.data.objects if obj.parent==rig and obj.type=='MESH']
bpy.ops.object.select_all(action='DESELECT')
for obj in [rig]+objects:obj.hide_set(False);obj.select_set(True)
for track in rig.animation_data.nla_tracks:track.mute=False
scene.frame_set(1)
bpy.ops.export_scene.gltf(filepath=str(ROOT/'rigged'/'Mes_Wielder.glb'),use_selection=True,
                          use_active_scene=True,export_format='GLB',export_animation_mode='NLA_TRACKS',
                          export_force_sampling=True,export_frame_range=False)
for track in rig.animation_data.nla_tracks:track.mute=True
rig.animation_data.action=bpy.data.actions['Mes_AttackPrimary']
scene.frame_end=43;scene.frame_set(1)
for obj in bpy.data.objects:
    if obj.type=='MESH':obj.hide_render=obj not in objects
rig.hide_render=False
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Soryeong_Mes_Animated.blend'))
meta=ROOT/'data'/'story_yokai_animations.json'
prior=json.loads(meta.read_text(encoding='utf-8'))
meta.write_text(json.dumps([e for e in prior if e['family_index']!=4]+report,indent=2),encoding='utf-8')
# Render each attack in full at 30 fps for timing review.
for obj in bpy.data.objects:
    if obj.type=='MESH':obj.hide_render=obj not in objects
camera=scene.camera
camera.location=(3.4,-7,2.9)
camera.rotation_euler=(Vector((0,-.10,.90))-camera.location).to_track_quat('-Z','Y').to_euler()
camera.data.ortho_scale=3.0
scene.render.resolution_x,scene.render.resolution_y=480,480
scene.cycles.samples=7
for name,last in [('Mes_AttackPrimary',43),('Mes_AttackSecondary',55)]:
    rig.animation_data.action=bpy.data.actions[name]
    for frame in range(1,last):
        scene.frame_set(frame)
        scene.render.filepath=str(ROOT/'previews'/'animation_frames'/f'{name}_refined_{frame:02d}.png')
        bpy.ops.render.render(write_still=True)
print('MES_DUAL_BLADE_REFINEMENT_COMPLETE',report,flush=True)
