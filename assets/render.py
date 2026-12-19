from PIL import Image
from pathlib import Path
im=Image.open('out/base.png').convert('RGBA')
for n in [16,32,128,256,512]:
    for k in (1,2):
        p=Path('out/icon.iconset')
        p.mkdir(exist_ok=True)
        im.resize((n*k,n*k),Image.Resampling.LANCZOS).save(p/('icon_%dx%d%s.png'%(n,n,'@2x' if k==2 else '')),optimize=True)
im.resize((256,256),Image.Resampling.LANCZOS).save('assets/icon.png',optimize=True)
im.save('assets/icon.ico',sizes=[(n,n) for n in [16,20,24,32,48,64,128,256]])
# The tray uses the silhouette only, so the arrow stays open at 16 px.
from PIL import ImageDraw
import struct
tray=Image.new("RGBA",(512,512))
draw=ImageDraw.Draw(tray)
outline=[]
for sign in (-1,1):
    import math
    pts=[]
    for i in range(129):
        angle=i*math.pi/128
        pts.append((256+sign*204*math.sin(angle)*(1-.18*math.cos(angle)),256-252*math.cos(angle)))
    outline.extend(pts if sign<0 else pts[::-1])
draw.polygon(outline,fill='white')
draw.polygon([(256,110),(408,290),(320,290),(320,404),(192,404),(192,290),(104,290)],fill=(0,0,0,0))
for name,color in [('light','white'),('dark','black')]:
    layer=Image.new('RGBA',tray.size,color)
    layer.putalpha(tray.getchannel('A'))
    layer.save('assets/'+name+'.ico',sizes=[(n,n) for n in [16,20,24,32,40,48]])
    if name=='dark':
        layer.resize((36,36),Image.Resampling.LANCZOS).save('assets/tray.png')
        layer.resize((16,16),Image.Resampling.LANCZOS).save('out/tray16.png')
with open('assets/icon.icns','wb') as out:
    blob=b''
    for code,n in [('icp4',16),('icp5',32),('ic07',128),('ic08',256),('ic09',512)]:
        data=Path(f'out/icon.iconset/icon_{n}x{n}.png').read_bytes()
        blob+=code.encode()+struct.pack('>I',len(data)+8)+data
    out.write(b'icns'+struct.pack('>I',len(blob)+8)+blob)
