"""Modeled buildings for seal, drainage and core-overload mechanics."""
import bpy
import json
import math
from pathlib import Path
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'boss_arenas'/'buildings'
OUT.mkdir(exist_ok=True)
recipe=(ROOT/'source'/'author_boss_arenas.py').read_text(encoding='utf-8')
exec(recipe[:recipe.index('def pavement(')])
OUT=ROOT/'boss_arenas'/'buildings'
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.name='Boss_Gimmick_Buildings'
scene.unit_settings.system='METRIC'
scene.render.fps=30
scene.frame_end=46
catalog=[]


def steps(b,width=3.4):
    for i in range(3):
        b.box((0,-1.6-i*.34,.075*(3-i)),(width,.40,.15*(3-i)),'basalt')


def shrine(kind):
    body,trim,glow,moving=[MeshBatch() for _ in range(4)]
    if kind==0:
        body.box((0,0,.27),(4.8,3.1,.54),'basalt')
        steps(body)
        body.box((0,.74,1.79),(3.43,.48,2.5),'brick',taper=.96)
        for s in [-1,1]:
            body.box((s*1.67,0,1.9),(.37,1.9,2.9),'brick',taper=.90)
            trim.box((s*1.67,-.85,1.97),(.45,.40,2.60),'cinnabar',taper=.95)
            trim.box((s*1.67,-.87,3.21),(.65,.58,.14),'gold')
        body.roof(0,0,3.43,5.3,3.7,1.14,'iron')
        trim.box((0,0,4.61),(4.4,.29,.21),'brick')
        for x in [-1.4,-.7,0,.7,1.4]:
            trim.box((x,-.96,3.27),(.15,.79,.20),'cinnabar')
        body.box((0,-.12,.83),(1.37,1.13,.63),'basalt',taper=.82)
        moving.beam((0,-.12,1.12),(0,-.12,2.45),.39,'scarlet',end=.16,sides=6)
        trim.box((0,-.82,2.63),(1.04,.10,.42),'gold')
        glow.box((0,-.88,2.63),(.62,.03,.18),'scarlet')
        for s in [-1,1]:
            body.box((s*1.10,-.95,.98),(.34,.31,.79),'iron')
            glow.box((s*1.10,-1.12,1.02),(.16,.025,.34),'ember')
        return [body,trim,glow,moving],(0,-2.7,0),(0,-.12,1.60),'SealShrine','봉인 사당'
    if kind==1:
        body.box((0,0,.27),(5.6,2.35,.54),'basalt')
        for s in [-1,1]:
            body.box((s*2.1,0,2.24),(.67,.92,3.94),'brick',taper=.85)
            trim.box((s*2.1,-.50,2.30),(.26,.09,1.47),'gold')
            glow.box((s*2.1,-.56,2.30),(.095,.035,1.16),'scarlet')
        body.roof(0,0,4.2,6.2,2.9,.98,'iron')
        body.box((0,0,4.14),(5.4,.79,.37),'cinnabar')
        for x in [-1.50,-.75,0,.75,1.50]:
            moving.box((x,0,2.11),(.14,.24,3.65),'iron')
        for z in [.62,1.56,2.84,3.72]:
            moving.box((0,0,z),(3.37,.29,.13),'gold')
        moving.box((0,-.20,2.05),(.72,.10,.72),'scarlet',math.pi/4,taper=.75)
        return [body,trim,glow,moving],(0,-1.85,0),(0,0,2.05),'SealGate','봉인 차단문'
    body.box((0,0,.25),(2.9,2.9,.5),'basalt')
    body.beam((0,0,.49),(0,0,1.42),1.08,'brick',end=.84,sides=8)
    body.beam((0,0,1.42),(0,0,3.18),.50,'iron',end=.37,sides=8)
    for s in [-1,1]:
        trim.beam((s*.19,0,2.9),(s*.89,0,3.65),.16,'bone',end=.03)
        trim.beam((s*.89,0,3.65),(s*.74,-.07,4.09),.07,'bone',end=.008)
    glow.beam((0,0,2.51),(0,0,3.56),.28,'scarlet',end=.075,sides=6)
    for z in [1.65,2.05,2.45]:
        trim.box((0,0,z),(1.14,.83,.12),'gold')
    moving.box((0,-.51,.98),(.59,.11,.36),'cinnabar')
    return [body,trim,glow,moving],(0,-1.85,0),(0,0,3),'SealRelay','봉인 중계탑'


def horizontal_wheel(batch,y,z,r):
    # Explicit torus mesh in the XZ plane, with a visible spindle and spokes.
    vertices=[]
    for j in range(24):
        a=j*math.tau/24
        for k in range(6):
            b=k*math.tau/6
            vertices.append(((r+.055*math.cos(b))*math.cos(a),y+.055*math.sin(b),
                             z+(r+.055*math.cos(b))*math.sin(a)))
    batch.add(vertices,[(j*6+k,j*6+(k+1)%6,((j+1)%24)*6+(k+1)%6,((j+1)%24)*6+k)
                         for j in range(24) for k in range(6)],'cinnabar')
    for i in range(4):
        a=i*math.pi/2
        batch.beam((0,y,z),(r*math.cos(a),y,z+r*math.sin(a)),.028,'pipe',sides=6)


def drainage(kind):
    body,trim,glow,moving=[MeshBatch() for _ in range(4)]
    body.box((0,0,.16),(5.4 if kind<2 else 3.2,3.8 if kind<2 else 3.2,.32),'slate')
    if kind==0:
        body.box((0,.3,1.55),(3.8,2.5,2.8),'peat',taper=.98)
        trim.box((0,.3,3.03),(4.24,2.9,.22),'pipe')
        for x in [-1.30,1.30]:
            body.box((x,-.97,1.74),(.81,.13,1.2),'black')
            for z in [1.3,1.55,1.80,2.05]:
                trim.box((x,-1.06,z),(.73,.12,.08),'pipe')
        body.box((0,-1.08,.85),(1.11,.72,1.25),'pipe')
        body.beam((0,-1.28,1.20),(0,-1.66,1.20),.11,'iron',sides=8)
        horizontal_wheel(moving,-1.73,1.20,.46)
        glow.box((0,-1.49,2.36),(1.14,.055,.27),'toxic')
        for s in [-1,1]:
            body.beam((s*1.9,.4,.70),(s*2.5,.4,.70),.29,'pipe',sides=12)
            trim.beam((s*2.4,.4,.70),(s*2.46,.4,.70),.36,'iron',sides=12)
        for z in [.8,1.1,1.4,1.7,2,2.3,2.6]:
            trim.beam((-1.3,1.63,z),(-.6,1.63,z),.032,'iron',sides=6)
        return [body,trim,glow,moving],(0,-2.4,0),(0,-1.73,1.20),'PumpHouse','배수 펌프실'
    if kind==1:
        for s in [-1,1]:
            body.box((s*1.87,0,1.66),(.70,1.3,3.0),'slate')
            trim.beam((s*1.87,0,.45),(s*1.87,0,3.7),.11,'iron',sides=8)
        body.box((0,0,3.47),(4.8,1.55,.38),'pipe')
        body.beam((0,0,3.65),(0,0,4.20),.18,'iron',sides=8)
        horizontal_wheel(trim,-.27,3.93,.40)
        moving.box((0,0,1.59),(3.35,.25,2.62),'pipe')
        for z in [.63,1.25,1.87,2.49]:
            moving.box((0,-.16,z),(3.04,.12,.10),'iron')
        for s in [-1,1]:
            glow.box((s*1.87,-.68,1.85),(.23,.035,.34),'toxic')
        trim.box((0,-1.20,.30),(4.45,.39,.22),'reed')
        return [body,trim,glow,moving],(0,-2.2,0),(0,0,1.59),'SluiceGate','독수 차단 수문'
    body.beam((0,0,.32),(0,0,3.39),1.10,'pipe',end=1.03,sides=16)
    body.beam((0,0,3.39),(0,0,3.85),1.12,'slate',end=.78,sides=16)
    for z in [.65,1.95,3.22]:
        trim.beam((0,0,z),(0,0,z+.10),1.16,'iron',sides=16)
    for s in [-1,1]:
        body.beam((s*.84,.2,2.65),(s*1.7,.2,2.65),.19,'pipe',sides=10)
        body.beam((s*1.7,.2,2.65),(s*1.7,.2,1.13),.19,'pipe',sides=10)
    glow.box((0,-1.083,1.93),(.31,.055,1.67),'toxic')
    moving.box((0,-1.18,.63),(.66,.16,.28),'pipe')
    return [body,trim,glow,moving],(0,-2.05,0),(0,-1.1,1.93),'FilterTower','독안개 여과탑'


def core_facility(kind):
    body,trim,glow,moving=[MeshBatch() for _ in range(4)]
    if kind==0:
        body.box((0,0,.23),(4.8,3.5,.46),'charcoal')
        for s in [-1,1]:
            body.box((s*1.59,.42,1.73),(.64,1.7,3.0),'concrete',taper=.81)
            trim.box((s*1.59,.42,3.25),(.94,2.04,.31),'light_stone')
            trim.box((s*1.6,-.47,1.84),(.31,.10,1.09),'charcoal')
            glow.box((s*1.6,-.54,1.84),(.14,.035,.86),'cyan')
        body.box((0,1.11,1.47),(2.65,.42,2.47),'charcoal')
        body.box((0,.40,.72),(1.75,1.40,.96),'concrete',taper=.80)
        glow.beam((0,.40,1.2),(0,.40,2.62),.34,'cyan',end=.09,sides=5)
        for s in [-1,1]:
            moving.box((s*.45,.26,1.82),(.38,1.05,1.50),'light_stone',s*.13,taper=.72)
        trim.box((0,-1.13,.83),(1.50,.62,1.1),'concrete',taper=.73)
        glow.box((0,-1.47,1.15),(.91,.075,.32),'cyan')
        return [body,trim,glow,moving],(0,-2.25,0),(0,-1.47,1.15),'CoreSanctum','석정 핵 제어소'
    if kind==1:
        body.box((0,0,.24),(4.2,2.1,.48),'charcoal')
        for s in [-1,1]:
            body.box((s*1.72,.1,1.43),(.68,1.3,2.43),'concrete',taper=.84)
            trim.box((s*1.72,-.59,1.58),(.45,.12,.82),'light_stone')
            glow.box((s*1.72,-.68,1.58),(.16,.05,.55),'cyan')
        for row in range(3):
            for col in range(4):
                moving.box(((col-1.5)*.65,0,.77+row*.60),(.60,.64,.55),
                           'light_stone' if (col+row)%2 else 'concrete',taper=.91)
        return [body,trim,glow,moving],(0,-1.75,0),(0,0,1.4),'CoreBarrier','분절 석정 방벽'
    body.box((0,0,.22),(3.6,3.6,.44),'charcoal')
    for angle in [0,math.pi/2,math.pi,math.pi*1.5]:
        x,y=math.cos(angle)*.98,math.sin(angle)*.98
        body.box((x,y,1.88),(.62,.62,3.32),'concrete',angle,taper=.77)
        trim.box((x,y,3.59),(.88,.87,.30),'light_stone',angle)
    body.beam((0,0,.44),(0,0,1.40),.66,'charcoal',end=.41,sides=8)
    glow.beam((0,0,1.40),(0,0,3.52),.43,'cyan',end=.12,sides=5)
    for z in [1.5,2.1,2.7]:
        moving.band((0,0,z),.73,.14,'light_stone',segments=8)
    trim.box((0,-1.16,.85),(.88,.14,.58),'concrete',taper=.8)
    return [body,trim,glow,moving],(0,-2.2,0),(0,0,2.4),'ResonanceTower','핵 공명탑'


def action(obj,asset_index):
    base=obj.location.copy()
    for frame in [1,16,46]:
        t=(frame-1)/45
        if asset_index==3:
            obj.rotation_euler.y=t*math.pi*1.5
        elif asset_index in (1,4):
            obj.location.z=base.z+t*2.8
        elif asset_index==7:
            obj.location.z=base.z-t*1.9
        else:
            obj.location.z=base.z-t*.52
        obj.keyframe_insert('location',frame=frame)
        obj.keyframe_insert('rotation_euler',frame=frame)
    clip=obj.animation_data.action
    clip.name='ACT_'+obj.name+'_Deactivate'
    obj.animation_data.action=None
    track=obj.animation_data.nla_tracks.new()
    track.name=clip.name
    track.strips.new(clip.name,1,clip)
    scene.frame_set(1)
    return clip.name


makers=[shrine,drainage,core_facility]
groups=[]
for boss,maker in enumerate(makers):
    group=bpy.data.collections.new(['HornKing','MireHound','StoneColossus'][boss])
    scene.collection.children.link(group)
    groups.append(group)
    for kind in range(3):
        index=boss*3+kind
        batches,interaction,focus,id,label=maker(kind)
        prefix=f'SM_BG_{index:02d}_{id}'
        objects=[batch.object(prefix+'_'+part,group)
                 for batch,part in zip(batches,['Structure','Trim','Energy','Mechanism'])]
        moving=objects[-1]
        # Pivot at the spindle prevents the valve wheel from orbiting its building.
        pivot=Vector(focus) if index==3 else Vector((0,0,0))
        for v in moving.data.vertices:
            v.co-=pivot
        moving.location=pivot
        clip=action(moving,index)
        markers=[]
        for name,point in [('INTERACT',interaction),('EFFECT_ORIGIN',focus)]:
            marker=bpy.data.objects.new(prefix+'_'+name,None)
            group.objects.link(marker)
            marker.location=point
            marker.empty_display_size=.25
            markers.append(marker)
        bpy.ops.object.select_all(action='DESELECT')
        for obj in objects+markers:
            obj.select_set(True)
        scene.frame_set(1)
        file=OUT/(prefix+'.glb')
        bpy.ops.export_scene.gltf(filepath=str(file),use_selection=True,use_active_scene=True,
                                  export_format='GLB',export_yup=True,export_animation_mode='NLA_TRACKS')
        catalog.append(dict(index=index,boss_index=boss,id=id,name=label,file=file.relative_to(ROOT).as_posix(),
                            nodes=[o.name for o in objects],clip=clip,interaction_blender=interaction,
                            effect_origin_blender=focus,origin='ground center',front_blender='-Y'))
        offset=Vector(((kind-1)*7.5,0,0))
        for obj in objects+markers:
            obj.location+=offset
        # Keyframes remain local to the exported building. A presentation-only
        # parent translates the object and its keys together for the overview.
        parent=bpy.data.objects.new('DISPLAY_'+id,None)
        group.objects.link(parent)
        parent.location=offset
        for obj in objects+markers:
            obj.location-=offset
            obj.parent=parent
        print('GIMMICK_BUILDING_READY',id,flush=True)

scene.world.use_nodes=True
scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.12,.16,.21,1)
scene.world.node_tree.nodes['Background'].inputs[1].default_value=.6
for position,energy,size in [((4,-8,13),2400,10),((-10,5,11),2000,8)]:
    bpy.ops.object.light_add(type='AREA',location=position)
    obj=bpy.context.object
    obj.data.energy=energy
    obj.data.size=size
    obj.rotation_euler=(-obj.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(11,-21,14))
camera=bpy.context.object
camera.rotation_euler=(Vector((0,0,1.5))-camera.location).to_track_quat('-Z','Y').to_euler()
camera.data.type='ORTHO'
camera.data.ortho_scale=24
scene.camera=camera
scene.render.engine='CYCLES'
scene.cycles.samples=16
scene.render.resolution_x=1600
scene.render.resolution_y=760
scene.render.resolution_percentage=100
scene.view_settings.view_transform='AgX'
scene.frame_set(1)
for boss,group in enumerate(groups):
    for other in groups:
        other.hide_render=other!=group
    scene.render.filepath=str(ROOT/'previews'/f'boss_gimmick_buildings_{boss}.png')
    bpy.ops.render.render(write_still=True)
for index,group in enumerate(groups):
    group.hide_render=index!=0
    group.hide_viewport=index!=0
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Boss_Gimmick_Buildings.blend'))
(ROOT/'data'/'boss_gimmick_buildings.json').write_text(json.dumps(dict(version=1,units='meters',assets=catalog),
                                                                  ensure_ascii=False,indent=2),encoding='utf-8')
print('GIMMICK_BUILDINGS_COMPLETE',flush=True)
