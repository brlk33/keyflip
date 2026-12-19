"""Use the app mark as a monochrome mask for both system themes."""
from PIL import Image
from pathlib import Path
p=Path('assets')
mask=Image.open('out/letter.png').getchannel('A')
def glyph(size,color,paused):
    alpha=mask.resize((size,size),Image.Resampling.LANCZOS)
    if paused:
        alpha=alpha.point(lambda x:round(x*.46))
    icon=Image.new('RGBA',(size,size),(color,color,color,255))
    icon.putalpha(alpha)
    return icon

for state in ('on','off'):
    paused=state=='off'
    for mode,c in [('light',249),('dark',22)]:
        sizes=(16,20,24,32,40,48)
        tiles=[glyph(n,c,paused) for n in sizes]
        path=p/f'{mode}-{state}.ico'
        tiles[-1].save(path,sizes=[(n,n) for n in sizes],append_images=tiles[:-1])
        resource=Image.open(path).ico
        for n in sizes:
            assert resource.getimage((n,n)).tobytes()==glyph(n,c,paused).tobytes()
        if mode=='dark':
            glyph(36,c,paused).save(p/f'tray-{state}.png',optimize=True)
        for size in (16,32):
            img=resource.getimage((size,size))
            dest=Image.new('RGB',(size,size),('#222222' if c>128 else '#fafafa'))
            dest.paste(img,mask=img)
            dest.save(f'out/{mode}-{state}-{size}.png')
sheet=Image.new('RGB',(192,64))
for j,mode in enumerate(('dark','light')):
    sheet.paste(('#222222' if j else '#fafafa'),(j*96,0,j*96+96,64))
    for i,state in enumerate(('on','off')):
        for size,y in ((16,4),(32,26)):
            sheet.paste(Image.open(f'out/{mode}-{state}-{size}.png'),(j*96+i*44+26-size//2,y))
sheet.save('out/review.png')
