# Icône de Prism Live (1024 x 1024) : python3 tools/icons/make-prism-icon.py plugins/Prism/Resources/prism-live-icon.png
# Carré arrondi sombre, Λ de RΛVIE en néon violet (un prisme), un faisceau blanc qui en ressort en éventail.
import sys, math
from PIL import Image, ImageDraw, ImageFilter, ImageChops
S=1024; K=2; W=S*K
def canvas(): return Image.new("RGBA",(W,W),(0,0,0,0))
# fond : carré arrondi noir violacé, dégradé radial
bg=Image.new("RGBA",(W,W),(0,0,0,0))
grad=Image.new("RGBA",(W,W))
px=grad.load()
cx,cy=W*0.5,W*0.42
for y in range(0,W,4):
    for x in range(0,W,4):
        d=math.hypot(x-cx,y-cy)/(W*0.75)
        t=max(0.0,1.0-d)
        c=(int(10+40*t*t),int(4+6*t*t),int(18+70*t*t),255)
        for dy in range(4):
            for dx in range(4):
                px[x+dx,y+dy]=c
mask=Image.new("L",(W,W),0)
m=int(W*0.04)
ImageDraw.Draw(mask).rounded_rectangle([m,m,W-m,W-m],radius=int(W*0.2),fill=255)
bg.paste(grad,(0,0),mask)
# Λ en néon (prisme)
apex=(W*0.5,W*0.2); left=(W*0.2,W*0.78); right=(W*0.8,W*0.78)
def lam(width,col):
    im=canvas(); d=ImageDraw.Draw(im)
    d.line([left,apex,right],fill=col,width=width,joint="curve")
    for p in (left,right,apex):
        r=width/2; d.ellipse([p[0]-r,p[1]-r,p[0]+r,p[1]+r],fill=col)
    return im
glow=lam(int(W*0.11),(144,0,255,255)).filter(ImageFilter.GaussianBlur(W*0.045))
mid=lam(int(W*0.075),(181,77,255,255))
core=lam(int(W*0.03),(240,220,255,255)).filter(ImageFilter.GaussianBlur(W*0.004))
# faisceau : une ligne laser qui traverse le Λ et sort en éventail (violet, rose, cyan)
beams=canvas(); d=ImageDraw.Draw(beams)
y0=W*0.56
d.line([(W*0.06,y0+W*0.03),(W*0.36,y0)],fill=(255,255,255,255),width=int(W*0.014))
src=(W*0.64,y0)
for ang,col in ((-0.10,(255,60,200,255)),(0.0,(181,77,255,255)),(0.10,(60,200,255,255))):
    d.line([src,(W*0.95,y0+math.tan(ang)*W*0.31+W*0.03)],fill=col,width=int(W*0.016))
beamglow=beams.filter(ImageFilter.GaussianBlur(W*0.012))
out=bg.copy()
for layer in (glow,glow,beamglow,beams,mid,core):
    l=Image.new("RGBA",(W,W)); l.paste(layer,(0,0),mask); out=Image.alpha_composite(out,l)
out=out.resize((S,S),Image.LANCZOS)
out.save(sys.argv[1])
out.resize((256,256),Image.LANCZOS).save(sys.argv[1].replace(".png","-256.png"))
