"""Refine the two story yokai and bake companion performance clips."""
import bpy
import bmesh
import json
import math
import os
from pathlib import Path
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
catalog_path=ROOT/'data'/'yokai_weapon_catalog.json'
catalog_data=json.loads(catalog_path.read_text(encoding='utf-8'))
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Yokai_Weapons.blend'))
scene=bpy.context.scene
M={m.name.removeprefix('MAT_YK_'):m for m in bpy.data.materials if m.name.startswith('MAT_YK_')}
recipe=(ROOT/'source'/'author_yokai_weapons.py').read_text(encoding='utf-8')
parts,catalog=[],[]
exec(recipe[recipe.index('def mat('):recipe.index('def companion(')])


def collar(z,width,depth,material):
    box((0,0,z),(width,depth,.065),material,.02)


def companion_shape(family,stage):
    mes=family==4
    glow='jade' if mes else 'gold'
    if stage==0:
        sphere((0,.02,.64),(.19,.145,.27),'cloth' if mes else 'shell')
        sphere((0,-.025,.99),(.235,.175,.235),'bone')
        # Model the brow as a curved cap instead of two separated eye spheres.
        for sign in [-1,1]:
            eye(sign*.087,-.193,1.005,glow,.044)
            rod((sign*.078,.015,.44),(sign*.12,-.035,.225),.048,'steel',.034)
            sphere((sign*.12,-.068,.20),(.072,.108,.047),'shell')
            rod((sign*.16,.015,.76),(sign*.31,-.025,.61),.053,'bone',.039)
            sphere((sign*.31,-.03,.60),(.054,.055,.065),'cloth')
            box((sign*.108,.035,.52),(.17,.21,.30),'bone' if mes else 'cloth',.04)
        collar(.79,.32,.27,'bone' if not mes else 'shell')
        box((0,-.153,.70),(.075,.032,.175),'jade' if mes else 'gold',.014)
        for z in [.61,.69,.77]:
            sphere((.048,-.168,z),(.012,.010,.012),'steel')
        if mes:
            # Surgical headdress and paired folded shear forearms.
            box((0,.0,1.20),(.42,.29,.095),'bone',.033)
            box((0,-.163,1.205),(.042,.024,.066),'red',.007)
            box((0,-.164,1.205),(.078,.025,.025),'red',.007)
            for sign in [-1,1]:
                blade(sign*.31,.015,.59,.26,.042,'edge',sign*.09)
                ring((sign*.295,.018,.575),.052,'jade',minor=.009)
            box((0,-.179,.935),(.16,.045,.052),'cloth',.018)
        else:
            box((0,.01,1.205),(.49,.34,.094),'cloth',.035)
            box((0,-.145,1.17),(.43,.24,.035),'shell',.015)
            sphere((0,-.183,1.235),(.049,.018,.039),'gold')
            for sign in [-1,1]:
                box((sign*.32,.035,.75),(.15,.19,.30),'shell',.038)
                ring((sign*.32,-.069,.80),.048,'gold',minor=.012)
                box((sign*.32,-.072,.705),(.063,.016,.068),'blue',.01)
            ring((0,.04,1.36),.082,'gold',minor=.013)
    elif stage==1:
        for sign in [-1,1]:
            sphere((sign*.208,.036,.797),(.096,.125,.062),'bone' if mes else 'steel')
            rod((sign*.18,-.069,.82),(sign*.24,-.07,.78),.014,'jade' if mes else 'gold')
        box((0,.175,.66),(.27,.10,.27),'bone' if mes else 'steel',.035)
    elif stage==2:
        for sign in [-1,1]:
            for j in range(3):
                box((sign*(.11+j*.018),.13,.54-j*.08),(.155,.045,.10),
                    'bone' if mes else 'cloth',.02)
            if mes:
                blade(sign*.28,.10,.75,.29,.039,'bone',sign*.13)
            else:
                rod((sign*.24,.16,.57),(sign*.27,.16,.99),.018,'gold')
                box((sign*.25,.17,.91),(.105,.038,.17),'cloth',.018)
    else:
        sphere((0,-.025,1.29),(.059,.044,.085),glow)
        for sign in [-1,1]:
            if mes:
                blade(sign*.20,.10,1.13,.26,.049,'bone',sign*.11)
            else:
                curve([(sign*.14,.10,1.22),(sign*.24,.11,1.30),(sign*.30,.08,1.40)],.034,'gold')
            sphere((sign*.23,-.015,.81),(.026,.024,.037),glow)


def weapon_shape(family,stage):
    mes=family==4
    for sign in [-1,1]:
        x=sign*(.11 if mes else .22)
        if stage==0:
            if mes:
                ring((x,0,-.12),.095,'shell',minor=.026)
                ring((x,-.006,-.12),.069,'jade',minor=.008)
                rod((x,0,-.025),(sign*.045,sign*.02,.24),.034,'steel',.043)
                blade(sign*.045,sign*.02,.22,.79,.067,'edge',sign*.25)
                blade(sign*.045,sign*.02-.037,.27,.64,.030,'bone',sign*.23)
            else:
                box((x,.03,.25),(.116,.175,.38),'shell',.035)
                grip=box((x,-.06,0),(.093,.15,.19),'cloth',.025)
                grip.rotation_euler.x=-.14
                box((x,.021,.45),(.13,.18,.085),'bone',.022)
                rod((x,.03,.46),(x,.03,.58),.042,'steel')
                ring((x,.03,.59),.045,'gold',rotation=(0,0,0),minor=.011)
                ring((x,-.07,.10),.064,'steel',rotation=(0,math.pi/2,0),minor=.009)
                box((x,-.074,.31),(.070,.028,.15),'bone',.016)
                sphere((x,-.094,.31),(.027,.013,.045),'gold')
                for z in [-.06,-.015,.03]:
                    box((x,-.139,z),(.066,.012,.012),'gold',.004)
        elif stage==1:
            if mes:
                blade(sign*.046,sign*.023+.03,.27,.55,.088,'shell',sign*.22)
            else:
                for j in range(3):
                    box((x,.064,.24+j*.071),(.157,.175,.042),'steel',.014)
                rod((x-sign*.07,.03,.20),(x-sign*.07,.03,.50),.016,'gold')
        elif stage==2:
            if mes:
                for j in range(3):
                    blade(sign*(.10+j*.035),.045,.42+j*.14,.13,.029,'bone',sign*.10)
            else:
                curve([(x+sign*.04,.07,.21),(x+sign*.10,.09,.13),(x+sign*.09,.11,.015)],.035,'bone')
                box((x,.133,.30),(.11,.035,.21),'cloth',.02)
        else:
            if mes:
                blade(sign*.06,sign*.025-.055,.32,.58,.014,'jade',sign*.22)
                sphere((sign*.045,-.082,.25),(.042,.023,.054),'jade')
            else:
                for side in [-1,1]:
                    box((x+side*.051,-.069,.39),(.013,.018,.25),'gold',.005)
                ring((x,.03,.566),.050,'blue',rotation=(0,0,0),minor=.009)


new_objects=[]
for index in [3,4]:
    family=catalog_data['families'][index]
    for form,maker in [('Companion',companion_shape),('Weapon',weapon_shape)]:
        desc=family['forms'][form]
        for stage,name in enumerate(desc['parts']):
            old=bpy.data.objects[name]
            old_data=old.data
            maker(index,stage)
            fresh=finish(family,form,stage)
            for obj in list(bpy.data.objects):
                if obj.type=='MESH' and obj.data==old_data:
                    obj.data=fresh.data
            bpy.data.objects.remove(fresh,do_unlink=True)
            old.data.name=name+'_Mesh'
            next(item for item in catalog_data['meshes'] if item['mesh']==name)['triangles']=sum(
                len(p.vertices)-2 for p in old.data.polygons)
            if form=='Weapon':
                for node in desc['export_nodes'][name]:
                    obj=bpy.data.objects[node]
                    obj.data=old.data.copy()
                    bm=bmesh.new()
                    bm.from_mesh(obj.data)
                    side=node.endswith('_L')
                    bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),
                                          plane_co=(0,0,0),plane_no=(1,0,0),dist=.000001,
                                          clear_inner=not side,clear_outer=side)
                    bmesh.ops.triangulate(bm,faces=list(bm.faces))
                    bm.to_mesh(obj.data)
                    bm.free()
        if form=='Companion':
            arm=bpy.data.armatures.new('RIG_'+family['id']+'_Companion')
            rig=bpy.data.objects.new(arm.name,arm)
            scene.collection.objects.link(rig)
            bpy.ops.object.select_all(action='DESELECT')
            rig.select_set(True)
            bpy.context.view_layer.objects.active=rig
            bpy.ops.object.mode_set(mode='EDIT')
            for bone,a,b,parent in [
                ('root',(0,0,0),(0,0,.2),None),('body',(0,0,.4),(0,0,.8),'root'),
                ('head',(0,0,.84),(0,0,1.16),'body'),
                ('arm.L',(-.19,0,.79),(-.32,0,.60),'body'),
                ('arm.R',(.19,0,.79),(.32,0,.60),'body')]:
                e=arm.edit_bones.new(bone);e.head=a;e.tail=b
                if parent:e.parent=arm.edit_bones[parent]
            bpy.ops.object.mode_set(mode='OBJECT')
            for name in desc['parts']:
                obj=bpy.data.objects[name]
                obj.vertex_groups.clear()
                groups={n:obj.vertex_groups.new(name=n) for n in arm.bones.keys()}
                for v in obj.data.vertices:
                    bone='head' if v.co.z>.86 else ('arm.L' if v.co.x<0 else 'arm.R') if abs(v.co.x)>.265 else 'body'
                    groups[bone].add([v.index],1,'REPLACE')
                mod=obj.modifiers.new('Companion skin','ARMATURE');mod.object=rig
                obj.parent=rig
            for clip,last in [('Idle',61),('Greet',46),('SkillCast',37)]:
                act=bpy.data.actions.new(f'{family["id"]}_Companion_{clip}')
                rig.animation_data_create();rig.animation_data.action=act
                for frame in range(1,last+1):
                    t=(frame-1)/(last-1);pulse=math.sin(math.pi*t)**2
                    for bone in rig.pose.bones:
                        bone.rotation_mode='XYZ';bone.rotation_euler=(0,0,0);bone.location=(0,0,0)
                    rig.pose.bones['root'].location.z=(.018*math.sin(math.tau*t) if clip=='Idle' else .10*pulse)
                    rig.pose.bones['head'].rotation_euler.z=.07*math.sin(math.tau*t) if clip=='Idle' else .19*pulse
                    for s,side in [(-1,'L'),(1,'R')]:
                        p=rig.pose.bones['arm.'+side]
                        p.rotation_euler.y=s*(.05*math.sin(math.tau*t) if clip=='Idle' else .46*pulse)
                    for p in rig.pose.bones:
                        p.keyframe_insert('rotation_euler',frame=frame);p.keyframe_insert('location',frame=frame)
                track=rig.animation_data.nla_tracks.new();track.name=act.name
                track.strips.new(act.name,1,act);rig.animation_data.action=None
            desc['rig']=rig.name
            desc['animations']=[t.name for t in rig.animation_data.nla_tracks]
        for variant in desc['variants']:
            bpy.ops.object.select_all(action='DESELECT')
            objects=[bpy.data.objects[n] for name in desc['parts'][:variant['evolution']+1] for n in desc['export_nodes'][name]]
            if form=='Companion':objects.append(rig)
            for obj in objects:obj.hide_set(False);obj.hide_render=False;obj.select_set(True)
            scene.frame_set(1)
            variant['animations']=desc.get('animations',[])
            bpy.ops.export_scene.gltf(filepath=str(ROOT/variant['file']),export_format='GLB',
                                      use_selection=True,export_animation_mode='NLA_TRACKS',
                                      export_animations=form=='Companion')
            for obj in objects:obj.hide_set(True);obj.hide_render=True
    family['polish_revision']=2
catalog_path.write_text(json.dumps(catalog_data,ensure_ascii=False,indent=2),encoding='utf-8')
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Yokai_Weapons.blend'))
print('STORY_YOKAI_POLISH_COMPLETE',flush=True)
