"""Render the authored emission halo into the transparent awakening flipbooks."""
import bpy
import json
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Yokai_Awakening_VFX.blend'))
scene=bpy.context.scene
scene.camera.data.ortho_scale=6.5
glare=next(node for node in scene.compositing_node_group.nodes if node.bl_idname=='CompositorNodeGlare')
glare.inputs['Strength'].default_value=2.0
glare.inputs['Size'].default_value=.28
path=ROOT/'data'/'yokai_awakening_vfx.json'
catalog=json.loads(path.read_text())
for effect in catalog['effects']:
    for obj in bpy.data.objects:
        if obj.type=='MESH':obj.hide_render=obj.name not in effect['nodes']
    for i,frame in enumerate(effect['sample_frames']):
        scene.frame_set(frame)
        scene.render.filepath=str(ROOT/'awakening'/'frames'/f'{effect["id"]}_{i:02d}.png')
        bpy.ops.render.render(write_still=True)
    effect['visual_revision']=2
    effect['rgba_bloom']=True
for obj in bpy.data.objects:
    if obj.type=='MESH':obj.hide_render=obj.name not in catalog['effects'][0]['nodes']
scene.frame_set(41)
path.write_text(json.dumps(catalog,indent=2))
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Yokai_Awakening_VFX.blend'))
print('AWAKENING_BLOOM_COMPLETE',flush=True)
