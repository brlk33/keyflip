"""Generate both installer panels at double resolution on macOS."""
from PIL import Image,ImageDraw,ImageFont
ink='#202020'
muted='#5E5E5E'
accent='#626262'
paper='#F8F8F7'
def text(x,y,s,size=15,weight='Medium',color=ink):
    f=ImageFont.truetype('/System/Library/Fonts/SFNS.ttf',size*2)
    f.set_variation_by_axes([100,17,400,600 if weight=='Semibold' else 400])
    d.text((x*2,y*2),s,fill=color,font=f,anchor='mm')
def canvas(w,h,bg):
    global img,d
    img=Image.new('RGB',(w*2,h*2),bg)
    d=ImageDraw.Draw(img)
def save(file):
    img.resize((img.width//2,img.height//2),Image.Resampling.LANCZOS).save(file)
def logo(cx,cy,size):
    im=Image.open('assets/icon.png').resize((2*size,2*size),Image.Resampling.LANCZOS)
    img.paste(im,(2*cx-size,2*cy-size),im)
canvas(164,314,paper)
logo(82,128,78)
text(82,185,'keyflip',22,'Semibold')
save('assets/banner.bmp')
canvas(560,340,paper)
text(280,43,'keyflip',25,'Semibold')
text(280,78,'перетащите keyflip в папку «программы»',16,'Medium',muted)
d.rounded_rectangle((56,218,1064,528),46,'white')
d.line((520,355,598,355),accent,5)
d.line([(578,335),(598,355),(578,375)],accent,5)
text(280,301,'shift дважды — исправить. ещё дважды — вернуть.',15,'Medium',muted)
save('assets/install.png')
