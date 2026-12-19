from PIL import Image,ImageDraw,ImageFont
f='/System/Library/Fonts/Supplemental/Arial'
bg='#F4EFEE'
ink='#2B2829'
blue='#0A66D8'
def text(x,y,s,size=15,bold=False,c=ink):
    d.text((x*2,y*2),s,fill=c,font=ImageFont.truetype(f+(' Bold' if bold else '')+'.ttf',size*2),anchor='mm')
def tile(x,y,w,h,r=14,color='#FDFBFA'):
    d.rounded_rectangle((2*x,2*y,2*(x+w),2*(y+h)),2*r,color)
def logo(x,y,size):
    im=Image.open('assets/icon.png').resize((2*size,2*size),Image.Resampling.LANCZOS)
    img.paste(im,(2*x,2*y),im)
img=Image.new('RGB',(328,628),bg);d=ImageDraw.Draw(img)
logo(42,35,80);text(82,140,'KeyFlip',25,True)
for x in [16,86]:
    tile(x,198,62,43,9,'#E1DBDA')
    tile(x,195,62,42,9)
    text(x+31,217,'Shift',15,True)
text(82,277,'RU    /    EN',13,True,blue)
img.resize((164,314),Image.Resampling.LANCZOS).save('assets/banner.bmp')
img=Image.new('RGB',(1120,680),bg);d=ImageDraw.Draw(img)
text(280,44,'KeyFlip',28,True)
text(280,79,'Перетащите KeyFlip в папку «Программы»',16,False,'#686264')
tile(32,108,496,158,24)
d.line((506,358,612,358),blue,6)
d.line([(582,328),(612,358),(582,388)],blue,6)
text(280,301,'Двойной Shift меняет раскладку. Ещё два — отменяют.',14,False,'#686264')
img.resize((560,340),Image.Resampling.LANCZOS).save('assets/install.png')
