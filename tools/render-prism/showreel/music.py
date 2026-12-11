import numpy as np, scipy.signal as sg, scipy.io.wavfile as wf
SR=44100; BPM=140.0; BEAT=60/BPM; BAR=4*BEAT; NB=62
N=int(NB*BAR*SR)+SR*2
rng=np.random.default_rng(7)
def t_(n): return np.arange(n)/SR
def mtof(m): return 440*2**((m-69)/12)
def lp(x,fc,q=0.707):
    b,a=sg.butter(2,min(fc,SR*0.45)/(SR/2)); return sg.lfilter(b,a,x)
def hp(x,fc):
    b,a=sg.butter(2,fc/(SR/2),'high'); return sg.lfilter(b,a,x)
def bp(x,lo,hi):
    b,a=sg.butter(2,[lo/(SR/2),hi/(SR/2)],'band'); return sg.lfilter(b,a,x)
def add(buf,pos,x,g=1.0):
    i=int(pos*SR); j=min(len(buf),i+len(x)); buf[i:j]+=g*x[:j-i]
def env(n,a=0.005,d=0.1,s=0.0,r=0.05,hold=None):
    tt=t_(n); e=np.ones(n)
    e=np.minimum(1,tt/max(a,1e-4))
    if hold is None: hold=n/SR
    dec=s+(1-s)*np.exp(-(tt-a).clip(0)/max(d,1e-4))
    e=e*dec
    rel=np.clip(1-(tt-hold)/r,0,1); return e*rel
def saw(f,n,ph=0):
    return 2*np.mod(ph+np.cumsum(np.full(n,f/SR)),1)-1
def supersaw(f,n,voices=7,det=0.18):
    out=np.zeros(n)
    for k in range(voices):
        d=(k-(voices-1)/2)/((voices-1)/2)*det*0.06
        out+=saw(f*(1+d),n,rng.random())
    return out/voices
# --- éléments
def kick():
    n=int(0.45*SR); tt=t_(n)
    f=45+120*np.exp(-tt/0.035); ph=2*np.pi*np.cumsum(f)/SR
    x=np.sin(ph)*np.exp(-tt/0.22); x=np.tanh(2.2*x)
    x[:200]+=rng.normal(0,0.4,200)*np.exp(-np.arange(200)/40)
    return x*0.95
def hat(open_=False):
    n=int((0.22 if open_ else 0.05)*SR); x=hp(rng.normal(0,1,n),7000)
    return x*np.exp(-t_(n)/(0.07 if open_ else 0.012))*0.3
def clap():
    n=int(0.3*SR); x=bp(rng.normal(0,1,n),900,4000); e=np.zeros(n)
    for o in (0,0.011,0.022): e+=np.exp(-np.clip(t_(n)-o,0,None)/0.012)*(t_(n)>=o)
    e+=0.6*np.exp(-t_(n)/0.12); return x*e*0.35
def snare(g=1.0):
    n=int(0.18*SR); tt=t_(n)
    x=bp(rng.normal(0,1,n),1200,7000)*np.exp(-tt/0.06)+0.5*np.sin(2*np.pi*190*tt)*np.exp(-tt/0.04)
    return x*0.35*g
def crash():
    n=int(2.5*SR); x=hp(rng.normal(0,1,n),4000); return x*np.exp(-t_(n)/0.8)*0.25
K=kick(); HC=hat(); HO=hat(True); CL=clap(); CR=crash()
chords=[[57,60,64],[53,57,60],[48,52,55],[55,59,62]]  # Am F C G
roots=[45,41,48,43]
drums=np.zeros(N); bass=np.zeros(N); pad=np.zeros(N); lead=np.zeros(N); fx=np.zeros(N); arp=np.zeros(N)
kicks=[]
def sec(b):
    if b<4: return 'intro'
    if b<30: return 'grooveA'
    if b<34: return 'break'
    if b<42: return 'drop'
    if b<58: return 'grooveB'
    return 'outro'
for b in range(NB):
    s=sec(b); t0=b*BAR; ci=b%4
    kick_on = s in('grooveA','drop','grooveB') or (s=='outro' and b<60)
    for q in range(4):
        tq=t0+q*BEAT
        if kick_on:
            add(drums,tq,K); kicks.append(tq)
        if s!='intro' or b>=2:
            if s not in('break',) or b>=32:
                add(drums,tq+BEAT/2,HO,0.55 if s!='intro' else 0.4)
        if s in('grooveA','drop','grooveB') and (b>=8 or s!='grooveA') and q in(1,3): add(drums,tq,CL)
        for e in range(4):
            if s in('grooveA','drop','grooveB') and b>=6 or s=='drop':
                add(drums,tq+e*BEAT/4,HC,0.35+0.25*(e==2))
    if s=='break' and b>=32:  # roulement
        steps=8 if b==32 else 16
        for k in range(steps):
            if b==33 and k>=14: continue
            g=0.4+0.6*((b-32)+k/steps)/2
            add(drums,t0+k*BAR/steps,snare(g))
    if b in(4,34,42): add(drums,t0,CR)
    # basse roulante en contretemps 16e (pas sur le temps)
    if s in('grooveA','drop','grooveB') or (s=='outro' and b<60):
        for q in range(4):
            for e in (1,2,3):
                n=int(BEAT/4*SR*0.9); f=mtof(roots[ci]-12+ (12 if (e==3 and s=='drop') else 0))
                x=lp(saw(f,n),300+900*(s=='drop')+400*(b%8>=4),)*env(n,0.002,0.06,0.3,0.01)
                add(bass,t0+q*BEAT+e*BEAT/4,x,0.55)
    # nappe
    n=int(BAR*SR)+int(0.3*SR)
    x=sum(supersaw(mtof(m),n,5,0.12) for m in chords[ci])
    cutoff={'intro':500+400*b,'grooveA':1800,'break':800+1500*(b-30)/4,'drop':4500,'grooveB':2000,'outro':1200-200*(b-58)}[s]
    x=lp(x,cutoff)*env(n,0.08 if s!='drop' else 0.005,2.0,0.7,0.3,BAR)
    add(pad,t0,x,0.22 if s!='drop' else 0.16)
    # arpège pluck
    if (s=="grooveA" and b>=12) or s in ("grooveB","break","drop"):
        notes=[chords[ci][k%3]+12*(1+(k//3)%2) for k in range(16)]
        for k,m in enumerate(notes):
            n=int(BEAT/4*SR); x=lp(saw(mtof(m),n)+0.5*saw(mtof(m)*1.005,n),2500 if s!='break' else 1200+800*(b-30))*env(n,0.002,0.07,0,0.01)
            add(arp,t0+k*BEAT/4,x,0.16)
    # lead (stabs / mélodie de drop)
    mel=[[76,76,72,74],[72,72,69,72],[67,67,64,67],[74,71,67,71]]
    if s=='drop' or (s=='grooveA' and b>=22) or (s=='break' and b<32):
        pattern=[0,0.75,1.5,2.5] if s!='break' else [0,1.5]
        for k,pq in enumerate(pattern):
            m=mel[ci][k]; L=0.6*BEAT if s!='break' else 1.4*BEAT; n=int(L*SR)
            x=supersaw(mtof(m),n,7,0.2)+0.5*supersaw(mtof(m-12),n,5,0.15)
            x=lp(x,6000 if s=='drop' else 2600)*env(n,0.003,0.25,0.5,0.06,L*0.9)
            add(lead,t0+pq*BEAT,x,0.28 if s=='drop' else 0.15)
# montée de bruit sur le break
i0,i1=int(30*BAR*SR),int(34*BAR*SR); n=i1-i0
ns=rng.normal(0,1,n); tt=np.linspace(0,1,n)
riser=np.zeros(n)
for k in range(16):
    a,bnd=k*n//16,(k+1)*n//16; fc=300*2**(5.5*k/16)
    riser[a:bnd]=bp(ns[a:bnd],fc,min(fc*3,18000))
riser*=tt**2*0.35; riser[-int(BEAT*SR):]*=np.linspace(1,0,int(BEAT*SR))**3
fx[i0:i1]+=riser
# sidechain
sc=np.ones(N)
for kt in kicks:
    i=int(kt*SR); m=int(BEAT*SR); seg=1-0.75*np.exp(-np.arange(m)/(0.09*SR))
    j=min(N,i+m); sc[i:j]=np.minimum(sc[i:j],seg[:j-i])
music=0.5*drums+ (1.3*bass+1.5*pad+2.4*lead+1.8*arp)*sc + 0.8*fx
# delay simple sur lead/arp
d=int(0.75*BEAT*SR); wet=np.zeros(N); src=(lead+arp)*sc
for k in range(1,4): wet[d*k:]+=src[:-d*k]*(0.35**k)
wet*=2.0
L=music+0.8*wet; R=music+0.8*np.roll(wet,int(0.012*SR))
st=np.stack([L,R],1)
fade=int(4*BAR*SR); end=int(NB*BAR*SR); st=st[:end]
st[-fade:]*=np.linspace(1,0,fade)[:,None]**1.5
st=np.tanh(st*1.1)  # glue
st/=np.max(np.abs(st))*1.12
wf.write('music.wav',SR,(st*32767).astype(np.int16))
print('ok',end/SR)
