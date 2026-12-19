"""Use the app mark as a monochrome mask for both system themes."""
from PIL import Image,ImageDraw
from pathlib import Path
p=Path('assets')
for state in ('on','off'):
    mask=Image.open('out/base.png').getchannel('A').resize((512,512), Image.Resampling.LANCZOS)
    if state=='off':
        mask=mask.point(lambda x:int(x*.55))
        pen=ImageDraw.Draw(mask)
        for width,fill in [(106,0),(54,238)]:pen.line([(49,461),(463,47)],fill=fill,width=width)
    for mode,c in [('light',255),('dark',0)]:
        tile=Image.new('RGBA',mask.size,(c,c,c,255))
        tile.putalpha(mask)
        tile.save(p/f'{mode}-{state}.ico',sizes=[(n,n) for n in [16,20,24,32,40,48]])
        if mode=='dark':tile.resize((36,36),Image.Resampling.LANCZOS).save(p/f'tray-{state}.png',optimize=True)
        for size in (16,32):
            img=tile.resize((size,size),Image.Resampling.LANCZOS)
            dest=Image.new('RGB',(size,size),('#222222' if c else '#fafafa'))
            dest.paste(img,mask=img)
            dest.save(f'out/{mode}-{state}-{size}.png')
sheet=Image.new('RGB',(192,64))
for j,mode in enumerate(('dark','light')):
    sheet.paste(('#222222' if j else '#fafafa'),(j*96,0,j*96+96,64))
    for i,state in enumerate(('on','off')):
        for size,y in ((16,4),(32,26)):
            sheet.paste(Image.open(f'out/{mode}-{state}-{size}.png'),(j*96+i*44+26-size//2,y))
sheet.save('out/review.png')
