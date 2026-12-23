# The race mode list's emblem of the team career: flat colours on the band's white, as the game's own (GP, TIME ATTACK).
# python3 emblem.py out.klg bold-font.ttf   (mods/logos/TEAM_CAREER.klg was made with FreeSansBold)
import struct, sys
from PIL import Image, ImageDraw, ImageFont
K=8; W,H=232,148
BAND=(228,228,228); BLACK=(20,20,20); BLUE=(24,168,240); GREY=(120,120,120); RED=(228,16,0)
im=Image.new('RGB',(W*K,H*K),BAND); d=ImageDraw.Draw(im)
def P(pts): return [(x*K,y*K) for x,y in pts]
def shield(cx,top,w,h,slant=0.22):
    # a slanted shield: the lean of the game's own GP letters
    base=[(-.5,0),(.5,0),(.5,.52),(.38,.76),(0,1),(-.38,.76),(-.5,.52)]
    return [(cx+x*w+(0.5-y)*h*slant, top+y*h) for x,y in base]
out=shield(116,4,112,116); inn=shield(116,10,98,102)
d.polygon(P(out),fill=BLACK)
mask=Image.new('L',im.size,0); ImageDraw.Draw(mask).polygon(P(inn),fill=255)
fill=Image.new('RGB',im.size,(245,245,245)); f=ImageDraw.Draw(fill)
s=0.22
def lean(x,y): return (x+(62-y)*s, y)
def quad(x0,y0,x1,y1,c): f.polygon(P([lean(x0,y0),lean(x1,y0),lean(x1,y1),lean(x0,y1)]),fill=c)
# the chequered flag of the lower half
n=12
for r in range(6):
    for c in range(-2,10):
        if (r+c)%2: quad(56+c*n,52+r*n,56+(c+1)*n,52+(r+1)*n,GREY)
# the livery: a wide stripe and a pin stripe down the shield
quad(94,0,118,130,RED); quad(122,0,129,130,BLACK)
im.paste(fill,(0,0),mask)
font=ImageFont.truetype(sys.argv[2],17*K)
t="TEAM CAREER"; b=d.textbbox((0,0),t,font=font); d.text(((W*K-(b[2]-b[0]))//2-b[0],126*K-b[1]),t,font=font,fill=BLACK)
im=im.resize((W,H),Image.LANCZOS).convert('RGBA')
open(sys.argv[1],'wb').write(b'KLG1'+struct.pack('<4i',W,H,0,0)+im.tobytes())
