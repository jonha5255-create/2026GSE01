"""Refit the support hand after the awakening cannon rails are mounted."""
import bpy
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
code=(ROOT/'source'/'author_yokai_awakenings.py').read_text(encoding='utf-8')
exec(code[:code.index('actors=[]')])
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Yokai_Awakenings.blend'))
scene=bpy.context.scene
meta_file=ROOT/'data'/'yokai_awakening_catalog.json'
meta=json.loads(meta_file.read_text(encoding='utf-8'))
entry=meta['skills'][1]
rig=bpy.data.objects['RIG_AW_SoulRifle']
act=bpy.data.actions[entry['clip']]
objects=[o for o in bpy.data.objects if o.parent==rig and o.type=='MESH']
for track in rig.animation_data.nla_tracks:track.mute=True
rig.animation_data.action=act
maximum=0
for frame in range(1,entry['frames']+1):
    scene.frame_set(frame)
    maximum=max(maximum,pose(rig,1,frame,entry['release_frame'],entry['frames']))
    for bone in rig.pose.bones:
        bone.keyframe_insert('rotation_quaternion',frame=frame,group=bone.name)
        bone.keyframe_insert('location',frame=frame,group=bone.name)
assert maximum<.005,maximum
entry['max_reach_error_m']=maximum
rig.animation_data.action=None
for track in rig.animation_data.nla_tracks:track.mute=False
bpy.ops.object.select_all(action='DESELECT')
for obj in [rig]+objects:obj.select_set(True)
bpy.ops.export_scene.gltf(filepath=str(ROOT/entry['file']),export_format='GLB',use_selection=True,
                          use_active_scene=True,export_animation_mode='NLA_TRACKS',export_force_sampling=True)
for track in rig.animation_data.nla_tracks:track.mute=True
meta_file.write_text(json.dumps(meta,ensure_ascii=False,indent=2),encoding='utf-8')
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'Yokai_Awakenings.blend'))
for obj in bpy.data.objects:
    if obj.type=='MESH':obj.hide_render=obj not in objects
rig.animation_data.action=act
for sample in range(20):
    scene.frame_set(1+round((entry['frames']-1)*sample/19))
    scene.render.filepath=str(ROOT/'previews'/'animation_frames'/f'SoulRifle_awakening_{sample:02d}.png')
    bpy.ops.render.render(write_still=True)
print('AWAKENING_RIFLE_REFIT_COMPLETE',maximum,flush=True)
