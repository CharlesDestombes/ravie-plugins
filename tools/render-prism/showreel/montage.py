import subprocess, numpy as np, sys, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W,H,FPS=1920,1080,30
BAR=4*60/140
P='/mnt/project-files/ravie-demos/'
FD='/usr/share/fonts/opentype/inter/'
def F(name,size): return ImageFont.truetype(FD+name,size)
VIOLET=(185,80,255); WHITE=(255,255,255); GREY=(205,200,220)
OUT=sys.argv[1] if len(sys.argv)>1 else 'demo.mp4'
LIMIT=int(sys.argv[2]) if len(sys.argv)>2 else None
START=int(sys.argv[3]) if len(sys.argv)>3 else 0

def text_img(lines, align='left', shadow=True, pad=40):
    """lines: list of (texte, police, couleur, espace_avant)"""
    tmp=ImageDraw.Draw(Image.new('RGBA',(1,1)))
    sizes=[tmp.textbbox((0,0),t,font=f) for t,f,c,g in lines]
    w=max(b[2] for b in sizes)+2*pad; h=sum(b[3]+g for b,(t,f,c,g) in zip(sizes,lines))+2*pad
    img=Image.new('RGBA',(w,h),(0,0,0,0)); d=ImageDraw.Draw(img); y=pad
    for b,(t,f,c,g) in zip(sizes,lines):
        y+=g; x=pad if align=='left' else (w-b[2])//2
        d.text((x,y),t,font=f,fill=c+(255,)); y+=b[3]
    if shadow:
        a=img.split()[3].filter(ImageFilter.GaussianBlur(10))
        sh=Image.new('RGBA',img.size,(0,0,0,0)); sh.putalpha(a.point(lambda v:min(255,int(v*1.6))))
        sh=Image.alpha_composite(Image.new('RGBA',img.size,(0,0,0,0)),Image.merge('RGBA',(*Image.new('RGB',img.size,(0,0,0)).split(),sh.split()[3])))
        img=Image.alpha_composite(sh,img)
    return img

def lower_third(eyebrow,title,sub):
    im=text_img([(eyebrow,F('Inter-Bold.otf',30),VIOLET,0),(title,F('InterDisplay-Black.otf',96),WHITE,4),(sub,F('Inter-SemiBold.otf',40),GREY,10)])
    bar=Image.new('RGBA',(10,im.height-70),VIOLET+(255,))
    out=Image.new('RGBA',(im.width+30,im.height),(0,0,0,0)); out.paste(bar,(10,40)); out.alpha_composite(im,(24,0)); return out

def center_title(big,small=None,bigsize=150):
    L=[(big,F('InterDisplay-Black.otf',bigsize),WHITE,0)]
    if small: L.append((small,F('Inter-SemiBold.otf',52),GREY,18))
    return text_img(L,'center')

def card(path,maxw,maxh,crop=None):
    im=Image.open(path).convert('RGB')
    if crop: im=im.crop(crop)
    s=min(maxw/im.width,maxh/im.height); im=im.resize((int(im.width*s),int(im.height*s)),Image.LANCZOS)
    return rounded(im)
def rounded(im,r=24):
    m=Image.new('L',im.size,0); ImageDraw.Draw(m).rounded_rectangle((0,0,im.width-1,im.height-1),r,fill=255)
    out=im.convert('RGBA'); out.putalpha(m)
    sh=Image.new('RGBA',(im.width+120,im.height+120),(0,0,0,0)); sm=Image.new('L',sh.size,0)
    ImageDraw.Draw(sm).rounded_rectangle((60,70,60+im.width,70+im.height),r,fill=200); sm=sm.filter(ImageFilter.GaussianBlur(28))
    sh.putalpha(sm); bd=Image.new('RGBA',sh.size,(0,0,0,0)); ImageDraw.Draw(bd).rounded_rectangle((58,58,62+im.width,62+im.height),r+2,fill=VIOLET+(160,))
    sh.alpha_composite(bd); sh.alpha_composite(out,(60,60)); return sh

def bar(b): return b*BAR
ease=lambda x: 1-(1-max(0,min(1,x)))**3
def env_alpha(t,t0,t1,fi=0.35,fo=0.35):
    if t<t0 or t>t1: return 0.0
    return min(1,(t-t0)/fi, (t1-t)/fo)

# --- éléments
scenes=[('TUNNEL','On fonce dans la musique'),('PARTICULES','Une pluie d’étincelles qui suit le kick'),
 ('KALÉIDOSCOPE','Des motifs en miroir'),('OSCILLOSCOPE','La forme du son, en direct'),
 ('TERRAIN','Un paysage rétro qui défile'),('LASERS','Comme un vrai show laser de club'),
 ('GLITCH','L’image se casse sur les basses'),('RÉTRO','Ambiance années 80'),
 ('TEXTE','Tes propres mots à l’écran'),('FRACTALE','Un zoom qui ne finit jamais'),
 ('BOUNCE','Le logo qui rebondit, comme les vieux lecteurs DVD'),('RUBANS','Des rubans de lumière'),
 ('FAISCEAUX','Des faisceaux qui bougent avec les vraies lyres')]
items=[]  # (t0,t1,img,mode,pos)
def add(t0,t1,img,mode,pos,fi=0.35,fo=0.35): items.append((t0,t1,img,mode,pos,fi,fo))
add(0.6,bar(4)-0.3,center_title('RAVIE PRISM','Des images qui dansent sur ta musique'),'pop','c',0.8,0.5)
for k,(nm,sub) in enumerate(scenes):
    b0=4+2*k
    add(bar(b0)+0.15,bar(b0+2)-0.15,lower_third(f'SCÈNE {k+1} / 13',nm,sub),'slide','bl',0.4,0.3)
add(bar(4)+0.1,bar(6)-0.2,text_img([('13 univers visuels, calés sur le rythme',F('Inter-Bold.otf',44),WHITE,0)]),'fade','tc')
add(bar(30)+0.2,bar(32)-0.2,center_title('La pause…','Prism ralentit avec la musique',110),'pop','c',0.6,0.4)
add(bar(32)+0.1,bar(34)-0.05,center_title('La montée…','Tout se prépare pour le drop',110),'pop','c',0.4,0.1)
add(bar(34),bar(35)-0.1,center_title('LE DROP !',None,220),'drop','c',0.05,0.25)
add(bar(35)+0.2,bar(42)-0.3,lower_third('AU DROP','TOUT S’EMBALLE','Prism sent le drop et change d’image à chaque mesure'),'slide','bl')
# Partie Prism Live : captures
slides=[
 (42,45,'L’INTERFACE','Dans Ableton (plug-in) ou en appli autonome Prism Live, sur PC et Mac',card(P+'prism-ameliorations/prism-ui.png',1300,720)),
 (45,48,'TES VIDÉOS','Tes propres clips, avec effets, couleurs et flou en rythme','CLIP'),
 (48,51,'TÉLÉCOMMANDE','Ton téléphone pilote le show (scanner le QR code et c’est parti)',card(P+'prism-live/prism-live-telephone.png',520,720)),
 (51,54,'LAUNCHPAD','Tout jouer du bout des doigts sur un Launchpad',card(P+'prism-ameliorations/prism-launchpad-plan.png',720,720)),
 (54,56,'LUMIÈRES','Lyres, lasers, stroboscope et fumée, en rythme (DMX)',card(P+'prism-live/prism-live-lumieres-simulateur.png',1320,720,(350,0,1572,1065))),
 (56,58,'PROJECTION','Se cale sur n’importe quel mur ou écran',card(P+'prism-live/prism-mapping-reglage.png',1500,700)),
]
slide_heads={s[0]:lower_third('PRISM LIVE',s[2],s[3]) for s in slides}
endcard=center_title('RAVIE PRISM','Prism (plug-in Ableton)  ·  Prism Live (PC et Mac)',150)
add(bar(58.5),bar(62)+1,endcard,'pop','c',0.8,1.2)

# clip vidéo
clipw,cliph=1248,702
clipproc=subprocess.Popen(['ffmpeg','-loglevel','error','-ss','6.0','-i',P+'prism-clips/prism-clips-demo.mp4','-t',str(bar(3)+0.5),'-vf',f'scale={clipw}:{cliph},fps=30','-f','rawvideo','-pix_fmt','rgb24','-'],stdout=subprocess.PIPE)
clipframes=[]
while True:
    b=clipproc.stdout.read(clipw*cliph*3)
    if len(b)<clipw*cliph*3: break
    clipframes.append(Image.frombytes('RGB',(clipw,cliph),b))
print(len(clipframes),'images de clip',flush=True)

dec=subprocess.Popen(['ffmpeg','-loglevel','error','-ss',str(START/FPS),'-i','prism.mp4','-f','rawvideo','-pix_fmt','rgb24','-'],stdout=subprocess.PIPE)
enc=subprocess.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s',f'{W}x{H}','-r',str(FPS),'-i','-',
    '-ss',str(START/FPS),'-i','music.wav','-map','0:v','-map','1:a','-c:v','libx264','-preset','medium','-crf','18','-pix_fmt','yuv420p',
    '-c:a','aac','-b:a','256k','-movflags','+faststart','-shortest',OUT],stdin=subprocess.PIPE)

def place(frame,img,pos,alpha,dx=0,dy=0,scale=1.0):
    if alpha<=0: return
    if scale!=1.0: img=img.resize((max(1,int(img.width*scale)),max(1,int(img.height*scale))),Image.BILINEAR)
    if alpha<1:
        a=img.split()[3].point(lambda v:int(v*alpha)); img=img.copy(); img.putalpha(a)
    if pos=='c': x,y=(W-img.width)//2,(H-img.height)//2
    elif pos=='bl': x,y=70,H-img.height-60
    elif pos=='tl': x,y=70,50
    elif pos=='tc': x,y=(W-img.width)//2,40
    frame.alpha_composite(img,(int(x+dx),int(y+dy)))

i=START
while True:
    b=dec.stdout.read(W*H*3)
    if len(b)<W*H*3: break
    t=i/FPS
    fr=Image.frombytes('RGB',(W,H),b)
    # section captures : fond flouté et assombri
    s0,s1=bar(42),bar(58)
    if s0-0.6<t<s1+0.6:
        k=min(1,(t-(s0-0.6))/0.6,((s1+0.6)-t)/0.6)
        small=fr.resize((W//8,H//8),Image.BILINEAR).filter(ImageFilter.GaussianBlur(3)).resize((W,H),Image.BILINEAR)
        small=Image.blend(small,Image.new('RGB',(W,H),(8,0,18)),0.45)
        fr=Image.blend(fr,small,k)
    fr=fr.convert('RGBA')
    if t>bar(58.5):
        k=min(1,(t-bar(58.5))/0.8)*0.55
        fr=Image.blend(fr,Image.new('RGBA',(W,H),(0,0,0,255)),k)
    # dégradé bas pour la lisibilité des titres
    for (b0,b1,ttl,sub,cd) in slides:
        t0,t1=bar(b0),bar(b1)
        if t0<=t<t1+0.01:
            a=env_alpha(t,t0,t1,0.4,0.35); u=(t-t0)/(t1-t0)
            if cd=='CLIP':
                j=min(len(clipframes)-1,int((t-t0)*FPS)); img=rounded(clipframes[j])
            else: img=cd
            place(fr,img,'c',a,0,115+30*(1-ease((t-t0)/0.6)),1.0+0.03*u)
            place(fr,slide_heads[b0],'tl',a,-60*(1-ease((t-t0)/0.5)),0)
    for (t0,t1,img,mode,pos,fi,fo) in items:
        if t0<=t<=t1:
            a=env_alpha(t,t0,t1,fi,fo)
            if mode=='slide': place(fr,img,pos,a,-80*(1-ease((t-t0)/0.45)))
            elif mode=='pop': place(fr,img,pos,a,0,0,0.94+0.06*ease((t-t0)/0.8))
            elif mode=='drop':
                sc=1.35-0.35*ease((t-t0)/0.25); place(fr,img,pos,a,0,0,sc)
            else: place(fr,img,pos,a)
    enc.stdin.write(fr.convert('RGB').tobytes())
    i+=1
    if LIMIT and i-START>=LIMIT: break
    if i%300==0: print(i,flush=True)
enc.stdin.close(); enc.wait(); print('fini',i)
