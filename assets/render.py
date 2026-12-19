"""Generate transparent file icons. Keep the edge legible at 16 pixels."""
import struct
from PIL import Image
from pathlib import Path
im=Image.open('out/base.png').convert('RGBA')
def scaled(image,n):
    return image.resize((n,n),Image.Resampling.LANCZOS)
im=scaled(im,1024)
icons={}
for width,sizes in [(11,[16,20,24,32]),(5,[48,64,128,256,512,1024])]:
    backing=scaled(Image.open(f'out/edge{width}.png').convert('RGBA'),1024)
    backing.alpha_composite(im)
    for n in sizes:
        icons[n]=scaled(backing,n)
scaled(im,256).save('assets/icon.png',optimize=True)
icons[256].save('assets/icon.ico',sizes=[(n,n) for n in icons if n<=256],
                append_images=[icon for n,icon in icons.items() if n<256])
with open('assets/icon.icns','wb') as out:
    blob=b''
    for code,n in [('icp4',16),('icp5',32),('ic07',128),('ic08',256),('ic09',512)]:
        path=Path(f'out/icon-{n}.png')
        icons[n].save(path,optimize=True)
        data=path.read_bytes()
        blob+=code.encode()+struct.pack('>I',len(data)+8)+data
    out.write(b'icns'+struct.pack('>I',len(blob)+8)+blob)
