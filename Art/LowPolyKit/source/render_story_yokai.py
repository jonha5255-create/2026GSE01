import bpy
import json
from pathlib import Path
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'Yokai_Weapons.blend'))
scene=bpy.context.scene
for obj in bpy.data.objects:
    if obj.type in ('MESH','FONT'):obj.hide_render=True
cat=json.loads((ROOT/'data'/'yokai_weapon_catalog.json').read_text(encoding='utf-8'))
for row,index in enumerate([3,4]):
    for col,(form,evo) in enumerate([('Companion',0),('Weapon',0),('Companion',3),('Weapon',3)]):
        desc=cat['families'][index]['forms'][form]
        names=desc['parts'][:evo+1] if form=='Companion' else desc['variants'][evo]['nodes']
        for name in names:
            src=bpy.data.objects[name]
            obj=bpy.data.objects.new('Review '+name,src.data)
            scene.collection.objects.link(obj)
            obj.location=(col*1.7,-row*2.6,0)
        cu=bpy.data.curves.new('Caption','FONT');cu.body=f'{cat["families"][index]["id"]}  {form}  E{evo}'
        cu.align_x='CENTER';cu.size=.092
        obj=bpy.data.objects.new('Caption',cu);scene.collection.objects.link(obj)
        obj.location=(col*1.7,-row*2.6-.65,.02)
        obj.rotation_euler=(.93,0,0)
        cu.materials.append(bpy.data.materials['MAT_YK_bone'])
camera=scene.camera
camera.location=(6.1,-9.5,7)
camera.rotation_euler=(Vector((2.55,-1.0,.60))-camera.location).to_track_quat('-Z','Y').to_euler()
camera.data.ortho_scale=8.9
scene.render.resolution_x,scene.render.resolution_y=1600,1050
scene.render.resolution_percentage=100;scene.cycles.samples=20
scene.render.filepath=str(ROOT/'previews'/'soryeong_mes_polished.png')
bpy.ops.render.render(write_still=True)
print('STORY_YOKAI_REVIEW_COMPLETE',flush=True)
