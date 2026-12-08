"""Timed mesh effects and transparent animation frames for five awakening skills."""
import bpy
import json
import math
import os
import random
from pathlib import Path
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
code=(ROOT/'source'/'author_weapon_vfx.py').read_text(encoding='utf-8')
exec(code[:code.index('defs=[')])
ROOT=Path(ROOT)
OUT=ROOT/'awakening'
OUT.mkdir(exist_ok=True)
FR=OUT/'frames'
FR.mkdir(exist_ok=True)
definitions=[
    ('Muk','MoonEclipse','blue',73,34),
    ('SoulRifle','SoulRailCannon','gold',79,40),
    ('Claw','NightHunter','violet',67,30),
    ('Soryeong','PhantomTerminus','gold',79,38),
    ('Mes','FateSever','jade',73,36),
]


def tag(obj,stage=0):
    obj['layer_stage']=stage
    return obj


def timed(obj,start,peak,end,n,initial=.001,maximum=1.0):
    for frame,scale in [(1,.001),(max(1,start),initial),(peak,maximum),
                         (max(peak,end-4),maximum*1.08),(end,.001),(n,.001)]:
        obj.scale=(scale,)*3
        obj.keyframe_insert('scale',frame=frame)
    if obj.get('orbit'):
        initial_angle=obj.rotation_euler.z
        for frame,angle in [(1,initial_angle),(peak,initial_angle+obj['orbit']),
                             (end,initial_angle+obj['orbit']*1.45)]:
            obj.rotation_euler.z=angle
            obj.keyframe_insert('rotation_euler',frame=frame)
    act=obj.animation_data.action
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:key.interpolation='LINEAR'
    track=obj.animation_data.nla_tracks.new();track.name=current_id
    track.strips.new(current_id,1,act);obj.animation_data.action=None


effects=[]
for index,(id,skill,color,n,release) in enumerate(definitions):
    current_id=id+'_Awakening_'+skill
    objects=[]
    for r in [.38,.59]:
        tag(arc(current_id+'_Charge_%s'%r,r,.018,-math.pi,math.pi,.025,color),-1)
    if index==0:
        tag(arc(current_id+'_Eclipse',1.65,.075,-math.pi,math.pi,.08,'blue'))
        tag(arc(current_id+'_MoonBlade',1.68,.28,-2.6,1.4,.10,'blue',.13))
        tag(arc(current_id+'_MoonEdge',1.76,.038,-2.5,1.30,.12,'white',.13))
        for i in range(9):
            a=i*math.tau/9
            tag(streak(current_id+'_LunarRay%d'%i,(1.9*math.cos(a),1.9*math.sin(a),.03),
                       (2.22*math.cos(a),2.22*math.sin(a),.03),.024,'blue'))
    elif index==1:
        for x in [-.15,0,.15]:
            tag(streak(current_id+'_Cannon_%s'%x,(x,-1.65,.06),(x,2.25,.06),
                       .10 if x==0 else .028,'white' if x==0 else 'gold'))
        for j in range(4):
            o=arc(current_id+'_Lens%d'%j,.30+j*.12,.029,-math.pi,math.pi,.05,'gold')
            o.location.y=-1.1+j*.72;tag(o)
        tag(star(current_id+'_Muzzle',(0,-1.45,.10),.56,'gold',8))
    elif index==2:
        for burst in range(3):
            for j in range(3):
                o=arc(current_id+'_Claw%d_%d'%(burst,j),1.20+j*.23,.065,-2.75,.70,.08+burst*.025,
                      'white' if j==1 else 'violet',.10)
                o.rotation_euler.z=burst*.86-.7;tag(o,burst)
        tag(star(current_id+'_PredatorEyeL',(-.28,.28,.13),.13,'violet',4))
        tag(star(current_id+'_PredatorEyeR',(.28,.28,.13),.13,'violet',4))
    elif index==3:
        for x in [-.68,.68]:
            tag(streak(current_id+'_Rail%s'%x,(x,-1.7,.04),(x,2.1,.04),.025,'gold' if x<0 else 'blue'))
        for j in range(11):
            y=-1.55+j*.32
            tag(streak(current_id+'_Sleeper%d'%j,(-.64,y,.045),(.64,y,.045),.022,'blue'))
        # A modeled spectral carriage outline appears within the converging rails.
        tag(mesh(current_id+'_Carriage',[(-.46,-1.2,.12),(.46,-1.2,.12),(.34,.50,.12),(-.34,.50,.12)],
                 [(0,1,2,3)],'blue'))
        for j in range(3):
            y=-.87+j*.42
            tag(streak(current_id+'_Window%d'%j,(-.27,y,.14),(.27,y,.14),.105,'gold'))
        tag(star(current_id+'_Headlight',(0,.71,.15),.30,'white',6))
    else:
        for sign in [-1,1]:
            tag(streak(current_id+'_Blade%d'%sign,(-1.55,-sign*1.55,.11),(1.55,sign*1.55,.11),.12,'jade'),0 if sign<0 else 1)
            tag(streak(current_id+'_Edge%d'%sign,(-1.55,-sign*1.55,.12),(1.55,sign*1.55,.12),.025,'white'),0 if sign<0 else 1)
        for j in range(12):
            x=-1.35+j*.25
            tag(streak(current_id+'_FateThread%d'%j,(x,-1.2,.035),(x+.25,1.2,.035),.008,'jade'),-1)
        tag(star(current_id+'_Sever',(0,0,.14),.52,'white',4),1)
        for r in [.75,1.12]:
            tag(arc(current_id+'_Suture%s'%r,r,.018,-math.pi,math.pi,.02,'jade'),1)
    # Layered aura and rotating fragments build up toward the release.
    for layer in range(3):
        radius=.73+layer*.21
        for sector in range(3):
            start=sector*math.tau/3+layer*.27
            o=arc(current_id+'_ChargingOrbit%d_%d'%(layer,sector),radius,.014,
                  start,start+1.38,.025+layer*.018,color)
            tag(o,-1);o['orbit']=(-1 if layer%2 else 1)*(1.4+layer*.25)
    if index==0:
        for j in range(5):
            o=arc(current_id+'_MoonAfterimage%d'%j,1.39+j*.10,.020,
                  -2.9+j*.11,1.20-j*.07,.035+j*.016,'blue',.12)
            tag(o,j%2)
        for j in range(14):
            a=j*math.tau/14
            r=2.12
            tag(star(current_id+'_MoonSigil%d'%j,(r*math.cos(a),r*math.sin(a),.04),
                     .055+(j%3)*.016,'white',4),1)
        o=arc(current_id+'_EclipseHalo',2.26,.021,-math.pi,math.pi,.02,'blue')
        tag(o,1);o['orbit']=.55
    elif index==1:
        for j in range(8):
            y=-1.30+j*.43
            for s in [-1,1]:
                a=(s*.24,y,.06);b=(s*(.46+j*.023),y+.25,.06)
                tag(streak(current_id+'_IonWake%d_%d'%(j,s),a,b,.018,'gold'),j%2)
        for j in range(3):
            o=arc(current_id+'_FocusReticle%d'%j,.72+j*.24,.016,-2.8,2.8,.04,'blue')
            o.location.y=.85
            tag(o,j%2);o['orbit']=(j-1)*.7
        tag(star(current_id+'_BarrelStar',(0,-1.39,.15),.70,'white',8))
    elif index==2:
        for burst in range(3):
            for j in range(3):
                o=arc(current_id+'_TalonEcho%d_%d'%(burst,j),1.38+j*.20,.019,
                      -2.80,.88,.04+burst*.018,'violet',.12)
                o.rotation_euler.z=burst*.86-.7
                tag(o,burst)
        for j in range(12):
            a=j*math.tau/12
            tag(star(current_id+'_PredatorShard%d'%j,(1.98*math.cos(a),1.98*math.sin(a),.09),
                     .095,'violet',3),j%3)
    elif index==3:
        for s in [-1,1]:
            for offset in [.04,.12]:
                x=s*(.68+offset)
                tag(streak(current_id+'_RailEcho%s_%s'%(s,offset),(x,-1.72,.03),(x,2.1,.03),
                           .007,'blue' if s>0 else 'gold'),1)
        for j in range(9):
            y=-1.2+j*.36
            for s in [-1,1]:
                x=s*(.97+.10*math.sin(j))
                tag(star(current_id+'_StationLight%d_%d'%(j,s),(x,y,.06),.060,
                         'blue' if s>0 else 'gold',4),1)
        for j in range(3):
            o=arc(current_id+'_TerminalGate%d'%j,.74+j*.18,.021,0,math.pi,.08,'gold',.10)
            o.location.y=1.00+j*.08;tag(o,j%2)
    else:
        for s in [-1,1]:
            for offset in [-.13,.13]:
                tag(streak(current_id+'_BladeEcho%s_%s'%(s,offset),(-1.55,-s*1.55+offset,.05),
                           (1.55,s*1.55+offset,.05),.014,'jade'),0 if s<0 else 1)
        for radius in [1.32,1.51]:
            for j in range(8):
                a=j*math.tau/8
                o=arc(current_id+'_BrokenFate%s_%d'%(radius,j),radius,.019,a,a+.45,.03,'jade')
                tag(o,1);o['orbit']=.28
        for j in range(12):
            a=j*math.tau/12
            x,y=1.90*math.cos(a),1.90*math.sin(a)
            tag(star(current_id+'_SeveredGem%d'%j,(x,y,.10),.075,'white',4),1)
    for j in range(32):
        a=j*math.tau/12;r=1.65+(j%3)*.16
        tag(streak(current_id+'_Spark%d'%j,(r*.83*math.cos(a),r*.83*math.sin(a),.07),
                   ((r+.17*(j%2))*math.cos(a),(r+.17*(j%2))*math.sin(a),.07),
                   .012 if j%3 else .022,'white' if j%5==0 else color),j%2)
    for obj in objects:
        stage=obj['layer_stage']
        if stage<0:
            timed(obj,1,release-6,release,n,maximum=.88)
        else:
            delay=stage*(4 if index==2 else 3)
            timed(obj,release-1+delay,release+2+delay,min(n-2,release+21+delay),n)
    scene.frame_start,scene.frame_end=1,n;scene.frame_set(1)
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:obj.select_set(True)
    if os.environ.get('ART_AW_VFX_RENDER_ONLY')!='1':
        bpy.ops.export_scene.gltf(filepath=str(OUT/(current_id+'_VFX.glb')),use_selection=True,
                                  use_active_scene=True,export_format='GLB',export_animation_mode='NLA_TRACKS',
                                  export_force_sampling=True)
    effects.append(dict(index=index,id=current_id,frames=n,release_frame=release,
                        glb='awakening/'+current_id+'_VFX.glb',nodes=[o.name for o in objects],
                        sample_frames=list(range(1,n+1,3)),atlas_fps=10,cell_px=256,columns=4,
                        anchor='attack_plane_center',source_plane='XY',source_normal='+Z'))
    for obj in objects:obj.hide_render=True
bpy.ops.object.camera_add(location=(0,0,8));scene.camera=bpy.context.object
scene.camera.data.type='ORTHO';scene.camera.data.ortho_scale=6.5
scene.render.engine='CYCLES';scene.cycles.samples=6
scene.render.film_transparent=True
scene.render.resolution_x,scene.render.resolution_y=256,256
scene.render.resolution_percentage=100
scene.render.image_settings.file_format='PNG';scene.render.image_settings.color_mode='RGBA'
scene.view_settings.view_transform='Standard'
# Bake a luminous halo into the RGBA flipbook, including its alpha falloff.
tree=bpy.data.node_groups.new('Awakening luminous finish','CompositorNodeTree')
tree.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
output=tree.nodes.new('NodeGroupOutput')
render=tree.nodes.new('CompositorNodeRLayers')
glare=tree.nodes.new('CompositorNodeGlare')
glare.inputs['Type'].default_value='Fog Glow'
glare.inputs['Quality'].default_value='High'
glare.inputs['Threshold'].default_value=.8
glare.inputs['Strength'].default_value=2.0
glare.inputs['Size'].default_value=.28
tree.links.new(render.outputs['Image'],glare.inputs['Image'])
luminance=tree.nodes.new('CompositorNodeRGBToBW')
tree.links.new(glare.outputs['Image'],luminance.inputs['Image'])
alpha=tree.nodes.new('ShaderNodeMath');alpha.operation='MAXIMUM';alpha.use_clamp=True
tree.links.new(render.outputs['Alpha'],alpha.inputs[0])
tree.links.new(luminance.outputs[0],alpha.inputs[1])
set_alpha=tree.nodes.new('CompositorNodeSetAlpha')
set_alpha.inputs['Type'].default_value='Replace Alpha'
tree.links.new(glare.outputs['Image'],set_alpha.inputs['Image'])
tree.links.new(alpha.outputs[0],set_alpha.inputs['Alpha'])
tree.links.new(set_alpha.outputs['Image'],output.inputs['Image'])
scene.compositing_node_group=tree
for effect in effects:
    for obj in bpy.data.objects:
        if obj.type=='MESH':obj.hide_render=obj.name not in effect['nodes']
    for i,frame in enumerate(effect['sample_frames']):
        scene.frame_set(frame)
        scene.render.filepath=str(FR/f'{effect["id"]}_{i:02d}.png')
        bpy.ops.render.render(write_still=True)
for obj in bpy.data.objects:
    if obj.type=='MESH':obj.hide_render=obj.name not in effects[0]['nodes']
scene.frame_set(36)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Yokai_Awakening_VFX.blend'))
(ROOT/'data'/'yokai_awakening_vfx.json').write_text(json.dumps(dict(effects=effects),indent=2))
print('AWAKENING_VFX_COMPLETE',flush=True)
