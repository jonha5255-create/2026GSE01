"""Dedicated dual-pistol and surgical-blade character performances."""
import bpy
import os
import json
import math
from pathlib import Path
from mathutils import Vector,Quaternion,Matrix

ROOT=Path(__file__).resolve().parents[1]
recipe=(ROOT/'source'/'fit_yokai_grip_poses.py').read_text(encoding='utf-8')
exec(recipe[:recipe.index('NAMES =')])
ROOT=Path(ROOT)
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Characters_Rigged.blend'))
scene=bpy.context.scene
scene.frame_start,scene.frame_end=1,49
source=bpy.data.objects[manifest['npc_rig']]
collection=bpy.data.collections.new('Story_Yokai_Performances')
scene.collection.children.link(collection)
appearance=manifest['npc_exports'][0]['parts']
meshes=[o for o in bpy.data.objects if o.type=='MESH' and o.name.startswith('SK_NPC_')
        and appearance.get(o.name.split('_')[2].lower())==int(o.name.split('_')[3])
        and o.name.split('_')[2].lower() not in ('prop','accessory')]
catalog=json.loads((ROOT/'data'/'yokai_weapon_catalog.json').read_text(encoding='utf-8'))
wanted={node for f in catalog['families'][3:] for v in f['forms']['Weapon']['variants']
        if v['evolution']==3 for node in v['nodes']}
with bpy.data.libraries.load(str(ROOT/'Yokai_Weapons.blend')) as (src,dst):
    dst.objects=[n for n in src.objects if n in wanted]
weapons={o.name:o for o in dst.objects}
grip_recipe=(ROOT/'source'/'fit_yokai_grip_poses.py').read_text(encoding='utf-8')
attachment_recipe=grip_recipe[grip_recipe.index('def attachment('):grip_recipe.index('def preview(')]
exec(attachment_recipe)
reports=[]
actors=[]
for index in [3,4]:
    family=catalog['families'][index]
    rig=source.copy();rig.data=source.data.copy();rig.animation_data_clear()
    rig.name='RIG_'+family['id']+'_Wielder';collection.objects.link(rig)
    rig.hide_render=False;rig.hide_set(False);reset(rig)
    bpy.context.view_layer.update()
    body=[]
    for original in meshes:
        obj=original.copy();obj.data=original.data.copy();obj.parent=rig
        collection.objects.link(obj);obj.hide_render=False;obj.hide_set(False)
        for mod in obj.modifiers:
            if mod.type=='ARMATURE':mod.object=rig
        body.append(obj)
    for side in ['L','R']:
        for node in family['forms']['Weapon']['variants'][3]['nodes']:
            if not node.endswith('_'+side):continue
            obj=bpy.data.objects.new('SK_'+family['id']+'_'+node,weapons[node].data.copy())
            collection.objects.link(obj)
            mount=attachment(rig,side,family['forms']['Weapon']['sockets']['grip_'+side],index)
            for v in obj.data.vertices:v.co=mount@v.co
            obj.vertex_groups.new(name='hand.'+side).add(list(range(len(obj.data.vertices))),1,'REPLACE')
            mod=obj.modifiers.new('Hand attachment','ARMATURE');mod.object=rig;obj.parent=rig
            body.append(obj)
    for clip,last in [('Ready',61),('AttackPrimary',31 if index==3 else 37),
                      ('AttackSecondary',49)]:
        act=bpy.data.actions.new(family['id']+'_'+clip)
        rig.animation_data_create();rig.animation_data.action=act
        max_error=0
        for frame in range(1,last+1):
            scene.frame_set(frame);reset(rig)
            t=(frame-1)/(last-1)
            for side,sign in [('L',-1),('R',1)]:
                if index==3:
                    # Alternating wrists recoil at separate moments.
                    peak=.28 if side=='R' else .62
                    pulse=math.exp(-((t-peak)/.065)**2) if clip!='Ready' else 0
                    lift=math.sin(math.pi*t)**2 if clip=='AttackSecondary' else 0
                    target=Vector((sign*(.22+.045*lift),-.37+.042*pulse,1.068+.065*lift))
                    delta=forward_frame((sign*.065,-1,.035+.22*pulse))
                else:
                    peak=.39 if side=='R' else .66
                    pulse=math.sin(math.pi*max(0,min(1,(t-peak+.20)/.40)))**2 if clip!='Ready' else 0
                    if clip=='AttackSecondary':pulse=math.sin(math.pi*t)**2
                    target=Vector((sign*(.30-.225*pulse),-.27-.095*pulse,1.00+.045*pulse))
                    delta=forward_frame((sign*(.65-1.04*pulse),-.82,.19))
                max_error=max(max_error,place_arm(rig,side,target,delta))
            rotate(rig,'chest',z=(.10*math.sin(math.tau*t) if index==4 and clip!='Ready' else .01*math.sin(math.tau*t)))
            for p in rig.pose.bones:
                p.keyframe_insert('rotation_quaternion',frame=frame,group=p.name)
        act.use_fake_user=True
        track=rig.animation_data.nla_tracks.new();track.name=act.name
        track.strips.new(act.name,1,act);rig.animation_data.action=None
        reports.append(dict(family_index=index,clip=act.name,frames=last,max_reach_error_m=max_error))
    bpy.ops.object.select_all(action='DESELECT')
    for obj in [rig]+body:obj.select_set(True)
    file=ROOT/'rigged'/(family['id']+'_Wielder.glb')
    bpy.ops.export_scene.gltf(filepath=str(file),use_selection=True,use_active_scene=True,
                              export_format='GLB',export_animation_mode='NLA_TRACKS',export_force_sampling=True)
    for track in rig.animation_data.nla_tracks:track.mute=True
    actors.append((rig,body,family['id']))
for col in scene.collection.children:col.hide_render=col!=collection
scene.world.use_nodes=True
scene.world.node_tree.nodes['Background'].inputs[1].default_value=.6
for pos in [(4,-6,7),(-4,2,6)]:
    bpy.ops.object.light_add(type='AREA',location=pos);o=bpy.context.object
    o.data.energy=900;o.data.size=6;o.rotation_euler=(-o.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(4,-7,3.6));cam=bpy.context.object
cam.rotation_euler=(Vector((0,0,.9))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.type='ORTHO';cam.data.ortho_scale=2.8;scene.camera=cam
scene.render.engine='CYCLES';scene.cycles.samples=8
scene.render.resolution_x,scene.render.resolution_y=480,480
scene.render.resolution_percentage=100
for rig,body,id in actors:
    for other,objects,_ in actors:
        for o in [other]+objects:o.hide_render=other!=rig
    rig.animation_data.action=bpy.data.actions[id+'_AttackPrimary']
    for frame in range(16):
        scene.frame_set(1+round(frame*(30 if id=='Soryeong' else 36)/15))
        scene.render.filepath=str(ROOT/'previews'/'animation_frames'/f'{id}_polished_{frame:02d}.png')
        bpy.ops.render.render(write_still=True)
    rig.animation_data.action=None
    for o in [rig]+body:o.hide_render=True
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Soryeong_Mes_Animated.blend'))
(ROOT/'data'/'story_yokai_animations.json').write_text(json.dumps(reports,indent=2),encoding='utf-8')
print('STORY_YOKAI_ANIMATIONS_COMPLETE',flush=True)
