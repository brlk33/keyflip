from PIL import Image,ImageDraw,ImageFont
import math
from pathlib import Path
p=Path('assets')
for mode,ink,bg in [('dark',0,'#fff'),('light',255,'#202020')]:
    preview=Image.new('RGB',(16*7,16),bg)
    for k in range(7):
        t=k/6
        step=(1-math.cos(math.pi*t))/2
        scale=1-.09*math.sin(math.pi*t)
        egg=Image.new('L',(512,512))
        draw=ImageDraw.Draw(egg)
        pts=[]
        for i in range(257):
            a=2*math.pi*i/256
            pts.append((256+229*math.sin(a)*(1-.13*math.cos(a))*scale,256-252*scale*math.cos(a)))
        draw.polygon(pts,fill=round(150+105*step))
        draw.rounded_rectangle((77,217,435,423),radius=103,fill=0)
        x=180+152*step
        draw.ellipse((x-66,254,x+66,386),fill=255)
        im=Image.new("RGBA",egg.size,(ink,ink,ink,255))
        im.putalpha(egg)
        im.save(p/f'{mode}{k}.ico',sizes=[(n,n) for n in [16,20,24,32,40,48]])
        if mode=='dark': im.resize((36,36),Image.Resampling.LANCZOS).save(p/f'tray{k}.png')
        small=im.resize((16,16),Image.Resampling.LANCZOS)
        preview.paste(small,(16*k,0),small)
    preview.resize((896,128),Image.Resampling.NEAREST).save('out/'+mode+'.png')
