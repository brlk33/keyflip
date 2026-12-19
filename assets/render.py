import struct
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
with open('assets/icon.icns','wb') as out:
    blob=b''
    for code,n in [('icp4',16),('icp5',32),('ic07',128),('ic08',256),('ic09',512)]:
        data=Path(f'out/icon.iconset/icon_{n}x{n}.png').read_bytes()
        blob+=code.encode()+struct.pack('>I',len(data)+8)+data
    out.write(b'icns'+struct.pack('>I',len(blob)+8)+blob)
