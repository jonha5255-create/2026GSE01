"""Package transparent flipbooks and verify all awakening exports."""
import json
import math
import shutil
import struct
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[1]
models=json.loads((ROOT/'data'/'yokai_awakening_catalog.json').read_text(encoding='utf-8'))
fx_catalog=json.loads((ROOT/'data'/'yokai_awakening_vfx.json').read_text(encoding='utf-8'))
font=ImageFont.truetype('C:/Windows/Fonts/malgunbd.ttf',21)
small=ImageFont.truetype('C:/Windows/Fonts/malgun.ttf',16)
issues=[]
checks=[]
board=Image.new('RGB',(2000,810),'#111925')
draw=ImageDraw.Draw(board)
for model,effect in zip(models['skills'],fx_catalog['effects']):
    index=model['index']
    motion_frames=[Image.open(ROOT/'previews'/'animation_frames'/f'{model["id"]}_awakening_{i:02d}.png').convert('RGB')
                   for i in range(20)]
    delays=[round((i+1)*model['frames']/30/20*100)*10-round(i*model['frames']/30/20*100)*10
            for i in range(20)]
    motion_frames[0].save(ROOT/'previews'/(model['id']+'_awakening.gif'),save_all=True,
                          append_images=motion_frames[1:],duration=delays,loop=0)
    frames=[Image.open(ROOT/'awakening'/'frames'/f'{effect["id"]}_{i:02d}.png').convert('RGBA')
            for i in range(len(effect['sample_frames']))]
    sheet=Image.new('RGBA',(1024,math.ceil(len(frames)/4)*256))
    gif=[]
    for i,image in enumerate(frames):
        sheet.paste(image,((i%4)*256,(i//4)*256))
        bounds=image.getchannel('A').getbbox()
        if bounds and (bounds[0]==0 or bounds[1]==0 or bounds[2]==256 or bounds[3]==256):
            issues.append([effect['id'],'clipped frame',i])
        background=Image.new('RGBA',(256,256),(17,25,37,255))
        background.alpha_composite(image);gif.append(background.convert('RGB'))
    atlas='awakening/'+effect['id']+'_atlas.png'
    sheet.save(ROOT/atlas)
    effect['atlas']=atlas;effect['rows']=math.ceil(len(frames)/4)
    gif[0].save(ROOT/'awakening'/(effect['id']+'.gif'),save_all=True,append_images=gif[1:],
                duration=100,loop=0,disposal=2)
    sample=min(19,round((model['release_frame']-1)/(model['frames']-1)*19))
    board.paste(motion_frames[sample],(index*400,47))
    peak=min(range(len(effect['sample_frames'])),
             key=lambda i:abs(effect['sample_frames'][i]-(effect['release_frame']+7)))
    board.paste(gif[peak].resize((350,350),Image.Resampling.LANCZOS),(index*400+25,449))
    draw.text((index*400+14,10),model['name'],font=font,fill='#e4eef8')
    draw.text((index*400+14,777),model['id'],font=small,fill='#adc8dc')
    model['effect_glb']=effect['glb'];model['effect_atlas']=atlas
    model['events']=[dict(frame=model['release_frame'],event='awakening_release')]
    if index==2:
        model['events'] += [dict(frame=model['release_frame']+4,event='second_rake'),
                           dict(frame=model['release_frame']+8,event='third_rake')]
    if model['max_reach_error_m']>.005:issues.append([model['id'],'hand reach error',model['max_reach_error_m']])
    for file in [model['file'],effect['glb']]+model['additive_part_files']:
        raw=(ROOT/file).read_bytes()
        magic,version,length=struct.unpack_from('<4sII',raw)
        if (magic,version,length)!=(b'glTF',2,len(raw)):issues.append([file,'GLB header'])
        n=struct.unpack_from('<I',raw,12)[0];g=json.loads(raw[20:20+n])
        if file in (model['file'],effect['glb']):
            if len(g.get('animations',[]))!=1:issues.append([file,'clip count'])
        if file==model['file']:
            if not g.get('skins'):issues.append([file,'missing skin'])
            for mesh in g['meshes']:
                for prim in mesh['primitives']:
                    if not all(k in prim['attributes'] for k in ('JOINTS_0','WEIGHTS_0','NORMAL')):
                        issues.append([file,'missing skin or normal attributes'])
        for a in g.get('accessors',[]):
            if any(not math.isfinite(x) for key in ['min','max'] for x in a.get(key,[])):
                issues.append([file,'nonfinite accessor'])
        checks.append(dict(file=file,meshes=len(g.get('meshes',[])),
                           clips=[a['name'] for a in g.get('animations',[])]))
board.save(ROOT/'previews'/'yokai_awakening_lineup.png')
(ROOT/'data'/'yokai_awakening_catalog.json').write_text(json.dumps(models,ensure_ascii=False,indent=2),encoding='utf-8')
(ROOT/'data'/'yokai_awakening_vfx.json').write_text(json.dumps(fx_catalog,indent=2),encoding='utf-8')
(ROOT/'data'/'yokai_awakening_validation.json').write_text(json.dumps(dict(files=checks,issues=issues),indent=2))
print('AWAKENING_ASSET_CHECKS',len(checks),issues)
assert not issues
