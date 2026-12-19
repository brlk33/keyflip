"""Generate high-contrast a| glyphs. No system font dependency."""
from PIL import Image,ImageDraw
from pathlib import Path
import subprocess
p=Path('assets')
for state in ('on','off'):
    cursor='<path d="M11.5 1H16V2.55H14.6V13.45H16V15H11.5V13.45H12.9V2.55H11.5Z"/>' if state=='on' else ''
    glyph='<path fill-rule="evenodd" d="M1.5 7C1.7 3 10.9 2.3 10.9 7.6V14H8.3V12.8C6.5 15.3 1 14.8 1 11.2C1 7.9 4.7 7.9 8.2 7.8C8.5 5.3 4.6 5.4 4.15 7ZM8.2 9.55C5.85 9.6 3.75 9.55 3.75 11.1C3.75 13.2 8.2 12.6 8.2 10.2Z"/>'
    if state=='off':glyph='<g transform="translate(2 0)">'+glyph+'</g>'
    svg='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" width="512" height="512">'+glyph+cursor+'</svg>'
    Path('out/tray.svg').write_text(svg)
    subprocess.run(['osascript','-l','JavaScript','-e',"""ObjC.import('Cocoa');let i=$.NSImage.alloc.initWithContentsOfFile('out/tray.svg');let b=$.NSBitmapImageRep.imageRepWithData(i.TIFFRepresentation); b.representationUsingTypeProperties(4,$({})).writeToFileAtomically('out/render.png',true)"""],check=True)
    mask=Image.open('out/render.png').getchannel('A').resize((512,512))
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
sheet=Image.new('RGB',(128,32))
for j,mode in enumerate(('dark','light')):
    for i,state in enumerate(('on','off')):
        sheet.paste(Image.open(f'out/{mode}-{state}-16.png'),(j*64+i*32,8))
        sheet.paste(Image.open(f'out/{mode}-{state}-32.png'),(j*64+i*32,0))
sheet.resize((768,192),Image.Resampling.NEAREST).save('out/review.png')
