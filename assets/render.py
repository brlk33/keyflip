"""One flat fill, including at the smallest file icon sizes."""
import struct
from PIL import Image
from pathlib import Path
mask=Image.open('out/base.png').getchannel('A')
def glyph(n,color):
    image=Image.new('RGBA',(n,n),color)
    image.putalpha(mask.resize((n,n),Image.Resampling.LANCZOS))
    return image

# System file pickers can put the same icon over light and dark surfaces.
icons={n:glyph(n,'#7c7c7a') for n in (16,20,24,32,48,64,128,256,512)}
glyph(256,'#202020').save('assets/icon.png',optimize=True)
glyph(256,'#faf9f5').save('assets/icon-light.png',optimize=True)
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
