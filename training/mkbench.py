# Renders known notes to audio. dev = used for tuning, test = held back (different seeds, keys, tempos AND different sounds).
import numpy as np,soundfile as sf,subprocess,os,pretty_midi as pm,sys
from scipy.signal import lfilter,butter,fftconvolve
SR=44100;SF=os.environ.get('SOUNDFONT','/usr/share/sounds/sf2/TimGM6mb.sf2');FS=os.environ.get('FLUIDSYNTH','fluidsynth')
MIN=[0,2,3,5,7,8,10];MAJ=[0,2,4,5,7,9,11]
def prog(r):
    root=r.integers(0,12);sc=MIN if r.random()<.7 else MAJ;deg=[[0,5,2,6],[0,3,5,4],[5,6,0,0],[0,2,3,5],[0,4,5,3]][r.integers(5)];return root,sc,deg
def pit(root,sc,d,o):return int(root+12*o+sc[d%7]+12*(d//7))
def swing(r,n,h=.004):return [(max(0,a+r.normal(0,h)),max(0,b),p,v) for a,b,p,v in n]
DIRTY=False
def gen(kind,r,bars=8):
    bpm=r.uniform(100,140);b=60/bpm;s=b/4;root,sc,deg=prog(r);N=[]
    rh=r.random(16)<(r.uniform(.45,1) if not DIRTY else r.choice([.5,.75,1.01,1.01]));rh[0]=1
    for bar in range(bars):
        d=deg[bar%4];t0=.25+bar*4*b
        if kind in('Synth','Guitar'):
            style=r.integers(5 if DIRTY else 3) if bar%4==0 else style
            for i in range(16):
                if not rh[i]:continue
                if style==0:ps=[pit(root,sc,d+k,4) for k in(0,2,4)]
                elif style==1:ps=[pit(root,sc,d+[0,2,4,7,4,2][i%6],4)]
                elif style==3:ps=[pit(root,sc,d+k,4) for k in(-7,-3,0,2)]
                elif style==4:ps=[pit(root,sc,d+k,4) for k in(0,2,4,7)][:int(r.integers(1,5))]
                else:ps=[pit(root,sc,d+[0,4,7,9][i%4],4)]+([pit(root,sc,d,3)] if i%4==0 else [])
                g=r.uniform(.45,.95) if not DIRTY else r.uniform(.75,1.0)
                N+=[(t0+i*s,t0+(i+g)*s,p,r.uniform(.55,1)) for p in ps]
        if kind in('Chords','Strings'):
            k=[1,2,4][r.integers(3)] if kind=='Chords' and not DIRTY else [1,2,4,8,16][r.integers(5)] if kind=='Chords' else [1,2][r.integers(2)]
            for i in range(k):
                ex=[0,2,4]+([6] if r.random()<.5 else [])+([-7] if r.random()<.5 else []);o=4
                N+=[(t0+i*4*b/k,t0+(i+.92)*4*b/k,pit(root,sc,(d+i*(k>2)*2)+e,o),r.uniform(.6,.95)) for e in ex]
        if kind in('Keys','Piano'):
            for i in range(0,16,int(r.integers(2,5))):
                N+=[(t0+i*s,t0+(i+2.6)*s,pit(root,sc,d+e,4),r.uniform(.4,.9)) for e in(0,2,4)]
            for i in range(16):
                if r.random()<.35:N.append((t0+i*s,t0+(i+r.uniform(.8,3))*s,pit(root,sc,int(r.integers(0,9)),5),r.uniform(.5,1)))
            N.append((t0,t0+3.6*b,pit(root,sc,d,2),r.uniform(.6,.9)))
        if kind=='Bass':
            for i in range(16):
                if rh[i]:N.append((t0+i*s,t0+(i+r.uniform(.5,.95))*s,pit(root,sc,d,2)-(12 if root+sc[d%7]>=9 else 0)+(12 if r.random()<.2 else 0),r.uniform(.7,1)))
        if kind in('Lead','Vocal'):
            i=0;q=int(r.integers(0,7)) if bar==0 else q
            while i<16:
                L=int(r.choice([1,2,3,4,6] if kind=='Lead' else [2,3,4,6,8]));L=min(L,16-i)
                if r.random()<.82:
                    if r.random()>.25:q=int(np.clip(q+r.integers(-3,4),-2,9))
                    N.append((t0+i*s,t0+(i+L*r.uniform(.8,.98))*s,pit(root,sc,q,5 if kind=='Lead' else 4),r.uniform(.6,1)))
                i+=L
        if kind=='Drums':
            for i in range(16):
                if i%4==0:N.append((t0+i*s,t0+i*s+.1,36,.95))
                if i in(4,12):N.append((t0+i*s,t0+i*s+.1,[38,39][int(root)%2],.9))
                if i%4==2 and root%3:N.append((t0+i*s,t0+i*s+.1,46,.8))
                elif rh[i]:N.append((t0+i*s,t0+i*s+.05,42,r.uniform(.4,.8)))
                if i==14 and bar%2 and r.random()<.7:N.append((t0+i*s,t0+i*s+.1,36,.8))
    # one note per pitch at a time
    N=sorted(swing(r,[(a,e,min(100,max(24,p)),v) for a,e,p,v in N]));L={};O=[]
    for a,e,p,v in N:
        if p in L and O[L[p]][1]>a-.004:
            if a-O[L[p]][0]<.03:continue
            O[L[p]]=(O[L[p]][0],a-.004)+O[L[p]][2:]
        L[p]=len(O);O.append((a,max(e,a+.03),p,v))
    return O,bpm
def fl(N,prg,drum=False):
    m=pm.PrettyMIDI();i=pm.Instrument(prg,is_drum=drum);i.notes=[pm.Note(int(v*127),p,a,e) for a,e,p,v in N];m.instruments.append(i);m.write('/tmp/r%s/x.'%os.getpid()+'mid')
    subprocess.run([FS,'-ni','-q','-R','0','-C','0','-g','0.6','-r',str(SR),'-F','/tmp/r%s/x.'%os.getpid()+'wav',SF,'/tmp/r%s/x.'%os.getpid()+'mid'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL);y,_=sf.read('/tmp/r%s/x.'%os.getpid()+'wav');return y.astype(float)
def saw(f,n,ph):
    t=(ph+f*np.arange(n)/SR)%1;dt=f/SR;y=2*t-1;m=t<dt;x=t[m]/dt;y[m]-=2*x-x*x-1;m=t>1-dt;x=(t[m]-1)/dt;y[m]-=x*x+2*x+1;return y
def syn(N,r,kind):
    T=int((max(e for _,e,_,_ in N)+2)*SR);out=np.zeros((T,2));v7=int(r.choice([1,3,5,7]));det=r.uniform(4,18);wave=r.choice(['saw','sq','mix']);A=r.uniform(.001,.012);D=r.uniform(.06,.5);S=r.uniform(.15,.9);R=r.uniform(.03,.2);cut=r.uniform(3,16);env=r.uniform(0,20);sub=r.uniform(0,.7) if kind=='Bass' else 0;vib=r.uniform(0,.25) if kind in('Lead','Vocal') else 0
    if kind=='Bass':cut=r.uniform(2,9);v7=min(v7,3)
    if kind in('Chords','Strings'):A=r.uniform(.005,.06);S=r.uniform(.6,1)
    for a,e,p,v in N:
        n=int((e-a+R*3)*SR);f=440*2**((p-69)/12);t=np.arange(n)/SR;w=np.zeros((n,2))
        for u in range(v7):
            c=(u-(v7-1)/2)/max(1,(v7-1)/2)*det if v7>1 else 0;ph=r.random();ff=f*2**(c/1200)
            if vib:
                k=np.cumsum(ff*2**(vib*np.sin(2*np.pi*5.5*t)*np.clip(t*4-.4,0,1)/12))/SR+ph;x=2*(k%1)-1
            else:x=saw(ff,n,ph)
            if wave!='saw':x2=saw(ff,n,(ph+.5)%1);x=(x-x2) if wave=='sq' else x-.5*x2
            pan=.5+.4*(c/det if v7>1 else 0);w[:,0]+=x*np.sqrt(1-pan);w[:,1]+=x*np.sqrt(pan)
        w/=np.sqrt(v7);w+=sub*np.sin(2*np.pi*f/(2 if kind!='Bass' else 1)*t)[:,None]
        g=np.minimum(1,t/A)*(S+(1-S)*np.exp(-t/D));k=int((e-a)*SR);g[k:]*=np.exp(-(t[k:]-t[k])/(R/3))
        # moving low-pass: blend of three fixed filters
        fe=f*(cut+env*np.exp(-t/(D*.6)));y=np.zeros_like(w);cs=np.array([2,5,12,30])*f;pos=np.clip(np.interp(np.log(fe),np.log(cs),range(4)),0,3)
        for q in range(4):
            bb,aa=butter(2,min(.95,cs[q]/(SR/2)));y+=lfilter(bb,aa,w,axis=0)*np.maximum(0,1-abs(pos-q))[:,None]
        i=int(a*SR);n=min(n,T-i);out[i:i+n]+=(y*g[:,None]*v)[:n]
    return out
def voice(N,r):
    # crude formant singer: glides, vibrato, breath
    T=int((max(e for _,e,_,_ in N)+1.5)*SR);t=np.arange(T)/SR;f=np.zeros(T);g=np.zeros(T);prev=None
    for a,e,p,v in N:
        i,j=int(a*SR),int(e*SR);tt=np.arange(j-i)/SR;st=(prev-p if prev is not None and a-pe<.08 else -r.uniform(.3,1.2));f[i:j]=p+st*np.exp(-tt/.022)+r.uniform(.1,.35)*np.sin(2*np.pi*5.6*tt)*np.clip(tt*4-.6,0,1)+r.normal(0,.08);g[i:j]=v*np.minimum(1,tt/.025)*np.minimum(1,(tt[-1]-tt+.001)/.04);prev,pe=p,e
    m=f>0;f=np.interp(t,t[m],f[m]);ph=np.cumsum(440*2**((f-69)/12))/SR;x=(2*(ph%1)-1)*g+r.normal(0,.03,T)*g;y=np.zeros(T)
    F=[(700,1200,2600),(400,1900,2600),(500,900,2500)][r.integers(3)]
    for q,c in enumerate(F):bb,aa=butter(1,[c*.88/(SR/2),c*1.12/(SR/2)],'band');y+=lfilter(bb,aa,x)*[1,.6,.35][q]
    bb,aa=butter(2,600/(SR/2));y+=.4*lfilter(bb,aa,x);return np.stack([y,y],1)
def fx(y,r):
    y=y/abs(y).max()
    if r.random()<.7:
        n=int(SR*r.uniform(.4,1.8));ir=r.normal(0,1,(n,2))*np.exp(-np.arange(n)/SR*r.uniform(4,10))[:,None];w=np.stack([fftconvolve(y[:,c],ir[:,c])[:len(y)] for c in(0,1)],1);y=y+w/abs(w).max()*r.uniform(.05,.25)
    if r.random()<.4:
        d=int(SR*r.uniform(.2,.4));z=np.zeros_like(y);z[d:]=y[:-d]*r.uniform(.1,.25);y=y+z
    if r.random()<.5:y=np.tanh(y*r.uniform(1,2.5))
    y=y/abs(y).max()*.7;return y+r.normal(0,10**(-r.uniform(55,75)/20),y.shape)
def dirty(y,r,bpm,kind):
    y=y/abs(y).max();T=len(y);t=np.arange(T)/SR
    if r.random()<.5:   # sidechain pump
        ph=((t-.25)*bpm/60)%1;y=y*(1-r.uniform(.2,.85)*np.exp(-ph*r.uniform(3,9)))[:,None]
    for k in('Drums','Vocal','Bass'):
        if r.random()<.45 and k!=kind:
            N,_=gen(k,r,8);z=fl(N,int(r.integers(0,9)) if k!='Vocal' else 53,k=='Drums');z=np.pad(z,((0,max(0,T-len(z))),(0,0)))[:T];y=y+z/abs(z).max()*10**(-r.uniform(18,38)/20)
    if r.random()<.6:
        b,a=butter(1,r.uniform(1500,9000)/(SR/2));w=r.uniform(.3,1);y=y*(1-w)+w*lfilter(b,a,y,axis=0)
    if r.random()<.3:b,a=butter(2,r.uniform(80,300)/(SR/2),'high');y=lfilter(b,a,y,axis=0) if kind!='Bass' else y
    y=y/abs(y).max()*.7
    if r.random()<.75:
        d='/tmp/r%s/'%os.getpid();sf.write(d+'m.wav',y,SR);subprocess.run(['ffmpeg','-y','-v','error','-i',d+'m.wav','-b:a',str(r.choice([64,96,128,160]))+'k',d+'m.mp3'],check=True);subprocess.run(['ffmpeg','-y','-v','error','-i',d+'m.mp3',d+'n.wav'],check=True);z,_=sf.read(d+'n.wav');z=np.pad(z,((0,max(0,T-len(z))),(0,0)))[:T]
        # the encoder delay is compensated by ffmpeg; check rather than assume
        a0,b0=y[:SR*4].mean(1),z[:SR*4].mean(1);c=fftconvolve(b0,a0[::-1]);lag=int(c.argmax()-len(a0)+1);y=np.roll(z,-lag,0) if abs(lag)<3000 else z
    return y
GM={'dev':dict(Keys=[4,16],Piano=[0,1],Guitar=[25,27],Strings=[48,50],Bass=[33,38],Lead=[80,73],Synth=[81],Chords=[89]),'test':dict(Keys=[5,17,18],Piano=[0,2,1],Guitar=[24,28,26],Strings=[49,51,44],Bass=[34,39,36],Lead=[81,65,68],Synth=[84,46],Chords=[90,88])}
GM['train']=dict(Keys=[4,5,16,19,6,7,2,11],Piano=[0],Guitar=[25,27,29,30,24],Strings=[48,50,52,54,91,92,94],Bass=[32,33,35,37,38],Lead=[80,82,73,71,56,66,85,75],Synth=[81,87,62,63,13,45,12,11],Chords=[89,91,95,80,81,61])
lst=[]
SETS=(('dev',1000,6),('test',9000,9)) if len(sys.argv)<2 else ((('train',50000+int(sys.argv[1]),int(sys.argv[2])),))
os.makedirs('/tmp/r%s'%os.getpid(),exist_ok=True)
DIRTY=len(sys.argv)>3
for sp,seed,n in SETS:
    for kind in['Synth','Chords','Keys','Piano','Guitar','Strings','Bass','Lead','Vocal','Drums']:
        for i in range(n):
            if sp=='train' and kind in('Piano','Drums'):continue
            r=np.random.default_rng([seed,i,len(kind),ord(kind[0]),ord(kind[-1])]);N,bpm=gen(kind,r);g=GM[sp].get(kind)
            if kind=='Drums':y=fl(N,[0,0,24,25,26,8,16,0,25][i%9],True)
            elif kind=='Vocal':y=voice(N,r) if i%3 else fl(N,([52,53,54] if sp!='test' else [53,85,54])[i//3%3])
            elif kind in('Synth','Chords','Bass','Lead') and i%3!=2:y=syn(N,r,kind)
            else:y=fl(N,g[i%len(g)])
            y=(fx(y,r) if not DIRTY else dirty(fx(y,r),r,bpm,kind)) if kind!='Drums' else y/abs(y).max()*.8
            fn=f'bench/{sp}{seed if sp=="train" else ""}_{kind}_{i}';sf.write(fn+'.wav',y,SR,subtype='FLOAT');np.savetxt(fn+'.ref',np.array(N));lst.append(f'{fn}.wav|{kind}|{fn}.csv')
if len(sys.argv)>1:open(f'bench/train{seed}.txt','w').write('\n'.join(lst)+'\n')
else:
    open('bench/dev.txt','w').write('\n'.join(l for l in lst if 'dev_' in l)+'\n')
    open('bench/test.txt','w').write('\n'.join(l for l in lst if 'test_' in l)+'\n')
