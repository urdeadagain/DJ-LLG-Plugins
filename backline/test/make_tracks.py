# Synthetic tracks with known key, tempo and chords: python3 make_tracks.py outdir [only this track]
import numpy as np, sys, os, json, wave
R=44100; rng=np.random.default_rng(3); out=sys.argv[1]; os.makedirs(out,exist_ok=True)
N=dict(C=0,Db=1,D=2,Eb=3,E=4,F=5,Gb=6,G=7,Ab=8,A=9,Bb=10,B=11); N.update({'C#':1,'D#':3,'F#':6,'G#':8,'A#':10})
def parse(c):
    m=c.endswith('m'); r=N[c[:-1] if m else c]; return r,m
def saw(f,n,h): 
    t=np.arange(n)/R; k=[i for i in range(1,h+1) if i*f<16000]; return sum(np.sin(2*np.pi*f*i*t+i)/i for i in k)
def env(n,a=.005,d=2.): t=np.arange(n)/R; e=np.minimum(1,t/a)*np.exp(-t*d); e[-300:]*=np.linspace(1,0,300); return e
def hz(p): return 440*2**((p-69)/12)
def track(name,key,bpm,prog,kind,barsper=1,reps=4):
    if len(sys.argv)>2 and name!=sys.argv[2]: return
    spb=60/bpm; bars=len(prog)*barsper*reps; x=np.zeros(int(bars*4*spb*R)+R//2)
    def add(b,l,s): 
        i=int(b*spb*R); x[i:i+len(s)]+=s[:len(x)-i]
    kr,km=parse(key); scale=[0,2,3,5,7,8,10] if km else [0,2,4,5,7,9,11]
    for b in range(bars):
        r,m=parse(prog[(b//barsper)%len(prog)]); tri=[r,r+(3 if m else 4),r+7]
        if kind in("pads","mix","mix2"):
            n=int(4*spb*R)
            for p in tri: add(b*4,4,.25*saw(hz(60+p%12),n,8)*env(n,.02,.3))
        if kind in('pluck',):
            for s in range(16): n=int(.24*spb*R); add(b*4+s/4,.25,.5*saw(hz(60+tri[s%3]%12+12*(s%4==3)),n,8)*env(n,.003,9))
        if kind in("mix","bass","mix2"):
            for s in range(8): n=int(.45*spb*R); add(b*4+s/2,.5,.6*saw(hz(36+r%12),n,6)*env(n,.004,4))
        if kind=='mix':
            for q in range(4):
                n=int(.3*R); t=np.arange(n)/R; add(b*4+q,1,1.1*np.sin(2*np.pi*(48*t+6*(1-np.exp(-t*30))))*np.exp(-t*14))
                n=int(.06*R); add(b*4+q+.5,1,.3*rng.standard_normal(n)*np.exp(-np.arange(n)/R*70))
        if kind=='vocal':  # sung line: chord tones on the beat, scale steps between, vibrato
            q=0
            while q<4:
                l=[1,1,.5,1.5][rng.integers(4)]; l=min(l,4-q); pc=tri[rng.integers(3)] if q in(0,2) or rng.random()<.6 else kr+scale[rng.integers(7)]
                n=int(l*.92*spb*R); t=np.arange(n)/R; f=hz(60+pc%12)*2**(.25*np.sin(2*np.pi*5.5*t)*np.minimum(1,t*3)/12); ph=2*np.pi*np.cumsum(f)/R
                add(b*4+q,l,.5*sum(np.sin(ph*k)*a for k,a in((1,1),(2,.6),(3,.5),(4,.2),(5,.12)))*env(n,.03,.4)); q+=l
    x+=rng.standard_normal(len(x))*2e-4; x*=.8/abs(x).max()
    with wave.open(f'{out}/{name}.wav','wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes((x*32767).astype('<i2').tobytes())
    src={'vocal':2,'bass':3}.get(kind,0); print(name,src,N[key.rstrip('m')],2 if km else 1,bpm,len(prog)*barsper,barsper*4,' '.join(f'{parse(c)[0]}{"m" if parse(c)[1] else "M"}' for c in prog))
P=[('Bm',128,['Bm','G','D','A']),('Am',124,['Am','F','C','G']),('C',130,['C','G','Am','F']),('Gm',130,['Gm','Eb','Bb','F']),('Fm',126,['Fm','Db','Ab','Eb']),('F#m',122,['F#m','D','E','C#m']),('D',100,['D','Bm','G','A']),('Eb',140,['Eb','Cm','Ab','Bb']),('Em',174,['Em','C','G','D']),('Dm',120,['Dm','Gm','Bb','C'])]
for i,(k,b,p) in enumerate(P):
    for kind in('pads','pluck','mix','vocal','bass'): track(f'{i}_{kind}',k,b,p,kind)
track('8bar_mix','Bm',128,['Bm','G','D','A','Em','G','F#m','A'],'mix',1,2); track('slow_pads','Am',124,['Am','F','Dm','E'],'pads',2,2)
# harder: loops that don't start on the home chord, borrowed chords
for i,(k,b,p) in enumerate([('Bm',128,['G','A','Bm','D']),('C',126,['F','G','C','Am']),('Am',124,['F','G','Am','Am']),('Em',130,['C','D','Em','Bm']),('Dm',128,['Bb','C','Dm','F']),('Am',126,['Am','D','F','E']),('G',120,['C','D','G','Em']),('Cm',132,['Ab','Bb','Cm','Gm'])]):
    for kind in('mix','vocal'): track(f'h{i}_{kind}2',k,b,p,kind)
