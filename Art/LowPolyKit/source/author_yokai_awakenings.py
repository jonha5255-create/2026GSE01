"""Five weapon awakening models, baked character motions and timed mesh VFX."""
import bpy
import json
import math
import os
from pathlib import Path
from mathutils import Vector,Quaternion,Matrix

ROOT=Path(__file__).resolve().parents[1]
DEST=ROOT/'awakening'
DEST.mkdir(exist_ok=True)
skill_defs=[
    ('Muk','월식참','MoonEclipse','blue',73,34),
    ('SoulRifle','혼령 관통포','SoulRailCannon','gold',79,40),
    ('Claw','야수의 밤','NightHunter','violet',67,30),
    ('Soryeong','망령 종착역','PhantomTerminus','gold',79,38),
    ('Mes','운명 절단','FateSever','jade',73,36),
]
grip_code=(ROOT/'source'/'fit_yokai_grip_poses.py').read_text(encoding='utf-8')
exec(grip_code[:grip_code.index('NAMES =')])
ROOT=Path(ROOT)
exec(grip_code[grip_code.index('def attachment('):grip_code.index('def preview(')])
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Characters_Rigged.blend'))
scene=bpy.context.scene
scene.render.fps=30
catalog=json.loads((ROOT/'data'/'yokai_weapon_catalog.json').read_text(encoding='utf-8'))
source=bpy.data.objects[manifest['npc_rig']]
appearance=manifest['npc_exports'][0]['parts']
base_meshes=[o for o in bpy.data.objects if o.type=='MESH' and o.name.startswith('SK_NPC_')
             and appearance.get(o.name.split('_')[2].lower())==int(o.name.split('_')[3])
             and o.name.split('_')[2].lower() not in ('prop','accessory')]
weapon_names={name for f in catalog['families'] for name in f['forms']['Weapon']['variants'][3]['nodes']}
with bpy.data.libraries.load(str(ROOT/'Yokai_Weapons.blend')) as (src,dst):
    dst.objects=[name for name in src.objects if name in weapon_names]
weapons={obj.name:obj for obj in dst.objects}
M={m.name.removeprefix('MAT_YK_'):m for m in bpy.data.materials if m.name.startswith('MAT_YK_')}
weapon_code=(ROOT/'source'/'author_yokai_weapons.py').read_text(encoding='utf-8')
parts=[]
exec(weapon_code[weapon_code.index('def mat('):weapon_code.index('def finish(')])


def awakening_parts(index,side):
    sign=-1 if side=='L' else 1
    x=sign*.22 if index==3 else sign*.045 if index==4 else 0
    if index==0:
        blade(0,.014,.43,1.18,.12,'blue',.17)
        for s in [-1,1]:
            curve([(s*.12,.02,.37),(s*.33,.01,.49),(s*.38,0,.75)],.047,'bone')
        ring((0,-.055,.37),.115,'blue',minor=.015)
    elif index==1:
        for s in [-1,1]:
            rod((s*.12,.10,.30),(s*.12,.10,1.15),.026,'gold')
            box((s*.16,.08,.56),(.14,.14,.36),'bone',.024)
        ring((0,.08,1.13),.115,'gold',rotation=(0,0,0),minor=.016)
        rod((0,.08,1.12),(0,.08,1.39),.045,'blue',.013)
    elif index==2:
        for xx in [-.096,0,.096]:
            blade(xx,.113,.17,.66,.035,'violet',xx*.80)
        curve([(-.11,.13,-.11),(-.19,.15,.12),(-.13,.15,.27)],.027,'bone')
        curve([(.11,.13,-.11),(.19,.15,.12),(.13,.15,.27)],.027,'bone')
    elif index==3:
        for s in [-1,1]:
            rod((x+s*.08,.03,.21),(x+s*.08,.03,.73),.014,'gold' if side=='L' else 'blue')
            blade(x+s*.065,.07,.23,.36,.024,'bone',s*.06)
        ring((x,.03,.63),.068,'gold' if side=='L' else 'blue',rotation=(0,0,0),minor=.010)
    else:
        blade(x,sign*.025-.075,.30,1.02,.022,'jade',sign*.31)
        for j in range(3):
            blade(sign*(.11+j*.04),.05,.45+j*.17,.18,.036,'bone',sign*.14)
        ring((sign*.11,-.025,-.12),.106,'jade',minor=.008)
    bpy.ops.object.select_all(action='DESELECT')
    for o in parts:o.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    bpy.ops.object.join()
    o=bpy.context.object
    scene.cursor.location=(0,0,0)
    bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    bpy.ops.object.transform_apply(location=False,rotation=True,scale=True)
    o.name=f'SM_AW_{index:02d}_{skill_defs[index][0]}_P04_{side}'
    parts.clear()
    return o


def ease(t):
    t=max(0,min(1,t))
    return t*t*(3-2*t)


def beats(frame,release,last):
    drive=ease((frame-release+7)/7)
    recover=ease((frame-release)/(last-release))
    wind=ease((frame-1)/(release-8))*(1-drive)
    return wind,drive*(1-recover),recover


def pose(rig,index,frame,release,last):
    reset(rig)
    w,h,r=beats(frame,release,last)
    turn=([.40,-.13,.38,.18,.27][index]*w+[-.60,.04,-.45,-.10,-.28][index]*h)
    translate_root(rig,(.025*math.sin(turn),-.035*h,-.055*w-.045*h))
    rotate(rig,'pelvis',z=turn*.25)
    rotate(rig,'spine',z=turn*.48,x=-.09*w+.12*h)
    rotate(rig,'chest',z=turn*.27)
    rotate(rig,'head',z=-turn*.62,x=.04*w)
    bpy.context.view_layer.update()
    error=0
    for side,sign in [('L',-1),('R',1)]:
        foot=rig.data.bones['foot.'+side].head_local.copy()
        foot.x+=sign*.045*(w+h)
        foot.y-=.073*h if side=='L' else -.018*h
        error=max(error,ik(rig,'thigh.'+side,'shin.'+side,'foot.'+side,foot,(0,-1,0)))
        global_rotation(rig,'foot.'+side,Quaternion((0,0,1),sign*.07*(w+h)) @
                        rig.data.bones['foot.'+side].matrix_local.to_quaternion())
    if index==1:
        right=Vector((.04,-.12+.035*h,.98+.015*w+.035*h))
        delta=forward_frame((0,-1,.08+.15*h))
        error=max(error,place_arm(rig,'R',right,delta))
        mount=attachment(rig,'R',catalog['families'][1]['forms']['Weapon']['sockets']['grip'],1)
        support=mount@Vector(catalog['families'][1]['forms']['Weapon']['sockets']['support_hand'])
        error=max(error,place_arm(rig,'L',support,forward_frame((.6,-.75,.1))))
        return error
    for side,sign in [('L',-1),('R',1)]:
        if index==0:
            if side=='R':
                target=Vector((.27+.055*w-.37*h,-.23+.18*w-.13*h,.92+.45*w-.03*h))
                direction=Vector((.45+.12*w-1.30*h,-.65+.80*w,.45+.48*w-.80*h)).normalized()
                delta=Vector((0,0,1)).rotation_difference(direction)
            else:
                target=Vector((-.27+.08*w,-.19-.10*w,.93+.19*w))
                delta=forward_frame((-.4,-.8,.3))
        elif index==2:
            sweep=math.sin((frame-release)*.44)*h
            target=Vector((sign*(.28+.09*w-.19*h),-.24+.14*w-.14*h,.96+.14*w+sign*.10*sweep))
            delta=forward_frame((sign*(.65-.99*h),-.72-.10*h,.12+.22*w+sign*.25*sweep))
        elif index==3:
            recoil=math.sin((frame-release)*1.1+sign)*.040*h
            target=Vector((sign*(.23+.06*w),-.29+.13*w-.085*h+recoil,1.06+.19*w+.04*h))
            delta=forward_frame((sign*.07,-.86+.3*w,.16+.69*w+.12*h))
        else:
            target=Vector((sign*(.29+.075*w-.25*h),-.26+.13*w-(.12 if side=='R' else .02)*h,
                           1.02+.23*w+sign*.11*h))
            delta=forward_frame((sign*(.65+.1*w-1.45*h),-.71,.30+.45*w-sign*.30*h))
        error=max(error,place_arm(rig,side,target,delta))
    return error


actors=[]
reports=[]
for index,(id,label,skill,color,last,release) in enumerate(skill_defs):
    group=bpy.data.collections.new('AWAKENING_'+id)
    scene.collection.children.link(group)
    rig=source.copy();rig.data=source.data.copy();rig.animation_data_clear()
    group.objects.link(rig);rig.name='RIG_AW_'+id
    rig.hide_set(False);rig.hide_render=False
    reset(rig);bpy.context.view_layer.update()
    character=[]
    for original in base_meshes:
        obj=original.copy();obj.data=original.data.copy();obj.parent=rig
        group.objects.link(obj);obj.hide_set(False);obj.hide_render=False
        for mod in obj.modifiers:
            if mod.type=='ARMATURE':mod.object=rig
        character.append(obj)
    weapon_nodes=[]
    sides=['R','L'] if index>=2 else ['R']
    for side in sides:
        names=[n for n in catalog['families'][index]['forms']['Weapon']['variants'][3]['nodes']
               if index<3 or n.endswith('_'+side)]
        extra=awakening_parts(index,side)
        # Export the additive P04 module before binding it to the hand.
        bpy.ops.object.select_all(action='DESELECT');extra.select_set(True)
        module=DEST/(extra.name+'.glb')
        bpy.ops.export_scene.gltf(filepath=str(module),use_selection=True,use_active_scene=True,
                                  export_format='GLB',export_animations=False)
        for name in names:
            obj=bpy.data.objects.new('SK_AW_'+id+'_'+side+'_'+name,weapons[name].data.copy())
            group.objects.link(obj);weapon_nodes.append((obj,side))
        for c in list(extra.users_collection):c.objects.unlink(extra)
        group.objects.link(extra);weapon_nodes.append((extra,side))
    for obj,side in weapon_nodes:
        sockets=catalog['families'][index]['forms']['Weapon']['sockets']
        grip=sockets['grip_'+side] if index>=3 else sockets['grip']
        mount=attachment(rig,side,grip,index)
        for v in obj.data.vertices:v.co=mount@v.co
        obj.vertex_groups.new(name='hand.'+side).add(list(range(len(obj.data.vertices))),1,'REPLACE')
        obj.parent=rig;mod=obj.modifiers.new('Hand binding','ARMATURE');mod.object=rig
        character.append(obj)
    act=bpy.data.actions.new(id+'_Awakening_'+skill)
    rig.animation_data_create();rig.animation_data.action=act
    maximum=0
    for frame in range(1,last+1):
        scene.frame_set(frame)
        maximum=max(maximum,pose(rig,index,frame,release,last))
        for bone in rig.pose.bones:
            bone.keyframe_insert('rotation_quaternion',frame=frame,group=bone.name)
            bone.keyframe_insert('location',frame=frame,group=bone.name)
    act.pose_markers.new('Awakening_Release').frame=release
    for fcurve in action_curves(act):
        for key in fcurve.keyframe_points:key.interpolation='LINEAR'
    track=rig.animation_data.nla_tracks.new();track.name=act.name
    track.strips.new(act.name,1,act);rig.animation_data.action=None
    bpy.ops.object.select_all(action='DESELECT')
    for obj in [rig]+character:obj.select_set(True)
    scene.frame_set(1);scene.frame_end=last
    file=DEST/(id+'_Awakening.glb')
    bpy.ops.export_scene.gltf(filepath=str(file),use_selection=True,use_active_scene=True,
                              export_format='GLB',export_animation_mode='NLA_TRACKS',
                              export_force_sampling=True,export_frame_range=False)
    track.mute=True
    actors.append((rig,character,group,act))
    reports.append(dict(index=index,id=id,name=label,skill=skill,color=color,frames=last,
                        release_frame=release,fps=30,file=file.relative_to(ROOT).as_posix(),
                        clip=act.name,max_reach_error_m=maximum,
                        additive_part_files=[f'awakening/SM_AW_{index:02d}_{id}_P04_{s}.glb' for s in sides]))
    print('AWAKENING_READY',id,maximum,flush=True)
for col in scene.collection.children:col.hide_render=True
for _,_,group,_ in actors:group.hide_render=False
for rig,objects,_,_ in actors:
    for obj in [rig]+objects:obj.hide_render=True
scene.world.use_nodes=True
scene.world.node_tree.nodes['Background'].inputs[1].default_value=.65
for pos in [(4,-6,7),(-4,3,6)]:
    bpy.ops.object.light_add(type='AREA',location=pos);obj=bpy.context.object
    obj.data.energy=1000;obj.data.size=6
    obj.rotation_euler=(-obj.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(3.5,-7,3.1));camera=bpy.context.object
camera.rotation_euler=(Vector((0,-.1,.95))-camera.location).to_track_quat('-Z','Y').to_euler()
camera.data.type='ORTHO';camera.data.ortho_scale=3.65;scene.camera=camera
scene.render.engine='CYCLES';scene.cycles.samples=7
scene.render.resolution_x,scene.render.resolution_y=400,400
scene.render.resolution_percentage=100
for report,(rig,objects,_,act) in zip(reports,actors):
    for obj in [rig]+objects:obj.hide_render=False
    rig.animation_data.action=act
    for sample in range(20):
        frame=1+round((report['frames']-1)*sample/19)
        scene.frame_set(frame)
        scene.render.filepath=str(ROOT/'previews'/'animation_frames'/f'{report["id"]}_awakening_{sample:02d}.png')
        bpy.ops.render.render(write_still=True)
    rig.animation_data.action=None
    for obj in [rig]+objects:obj.hide_render=True
first=actors[0]
for obj in [first[0]]+first[1]:obj.hide_render=False
first[0].animation_data.action=first[3]
scene.frame_set(reports[0]['release_frame']);scene.frame_end=reports[0]['frames']
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Yokai_Awakenings.blend'))
(ROOT/'data'/'yokai_awakening_catalog.json').write_text(json.dumps(dict(version=1,skills=reports),
                                                                    ensure_ascii=False,indent=2),encoding='utf-8')
print('YOKAI_AWAKENING_MODELS_COMPLETE',flush=True)
