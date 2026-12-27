import numpy as np,torch,subprocess,soundfile as sf,sys,re
from scipy.signal import butter,lfilter
import mkbench_lib as mb
SR=44100;torch.manual_seed(0);KIT=[36,38,39,42,46]
def hit(k,q,v,r):
    n=int(SR*1.0);t=np.arange(n)/SR;nz=lambda:q['rng'].normal(0,1,n)
    def bp(x,a,b):bb,aa=butter(2,[a/(SR/2),min(.97,b/(SR/2))],'band');return lfilter(bb,aa,x)
    if k==36:y=np.sin(2*np.pi*(q['kf']*t+q['ks']/q['kd']*(1-np.exp(-t*q['kd']))))*np.exp(-t*q['ka'])+q['kc']*bp(nz(),1500,9000)*np.exp(-t*400)
    elif k==38:y=q['st']*(np.sin(2*np.pi*q['sf']*t)+.6*np.sin(2*np.pi*q['sf']*1.7*t))*np.exp(-t*q['sa'])+.7*bp(nz(),q['s1'],q['s2'])*np.exp(-t*q['sn'])
    elif k==39:
        e=np.zeros(n);
        for j in range(4):i=int(q['cg']*j*SR);e[i:]+=np.exp(-t[:n-i]*(180 if j<3 else q['ca']))
        y=bp(nz(),q['c1'],q['c2'])*e
    else:
        f=q['hf'];m=sum(np.sign(np.sin(2*np.pi*f*z*t)) for z in(1,1.34,1.79,2.23,2.71,3.33));bb,aa=butter(3,q['hh']/(SR/2),'high');y=lfilter(bb,aa,q['hm']*m/3+(1-q['hm'])*nz())*np.exp(-t*(q['hc'] if k==42 else q['ho']))
    y=y/abs(y).max();return y*v
def kit(r):
    u=r.uniform;return dict(rng=np.random.default_rng(int(r.integers(1e9))),kf=u(38,65),ks=u(60,260),kd=u(20,60),ka=u(4,18),kc=u(0,.5),st=u(.1,.8),sf=u(150,260),sa=u(12,40),s1=u(500,1800),s2=u(6000,15000),sn=u(8,30),cg=u(.007,.013),ca=u(10,35),c1=u(600,1100),c2=u(2200,6000),hf=u(280,600),hm=u(0,1),hh=u(5500,9500),hc=u(35,110),ho=u(4,14))
def clip(r):
    N,_=mb.gen('Drums',r,8);N=[(a,e,(39 if p==38 else p) if r_c else p,v) for r_c in [r.random()<.4] for a,e,p,v in N];q=kit(r);T=int((N[-1][0]+2)*SR);bus=np.zeros(T);g={36:1,38:u(r,.4,.9),39:u(r,.35,.8),42:u(r,.12,.45),46:u(r,.15,.5)};last=None
    for a,e,p,v in sorted(N):
        i=int(a*SR);h=hit(p,q,v*g[p],r)
        n=min(len(h),T-i);bus[i:i+n]+=h[:n]
    if r.random()<.6:bus=np.tanh(bus*r.uniform(1,3))
    if r.random()<.5:
        m=int(SR*r.uniform(.2,.9));ir=r.normal(0,1,m)*np.exp(-np.arange(m)/SR*r.uniform(6,16));w=mb.fftconvolve(bus,ir)[:T];bus=bus/abs(bus).max()+w/abs(w).max()*r.uniform(.03,.15)
    return bus/abs(bus).max()*.8,N
def u(r,a,b):return r.uniform(a,b)
def write(sp,seed,n):
    L=[]
    for i in range(n):
        r=np.random.default_rng([seed,i]);
        if sp=='dtrain' and i%4==0:N,_=mb.gen('Drums',r,8);y=mb.fl(N,[0,24,8,16,40][i//4%5],True);y=y.mean(1);y/=abs(y).max()
        else:y,N=clip(r)
        f=f'bench/{sp}_Drums_{i}';sf.write(f+'.wav',y,SR,subtype='FLOAT');np.savetxt(f+'.ref',np.array(N));L.append(f'{f}.wav|Drums|{f}.csv')
    open(f'bench/{sp}.txt','w').write('\n'.join(L)+'\n')
if sys.argv[1]=='gen':write('dtrain',777,260);write('dtest',31337,20);sys.exit()
def load(f):
    F=np.fromfile(f+'.csv.dfeat','<f4').reshape(-1,81);R=np.loadtxt(f+'.ref',ndmin=2);Y=np.zeros((len(F),5));
    for a,e,p,v in R:
        d=abs(F[:,0]-a);j=np.argmin(d)
        if d[j]<.035:Y[j,KIT.index(int(p))]=1
    return F[:,1:],Y
D=[load(f'bench/dtrain_Drums_{i}') for i in range(260)];X=torch.tensor(np.concatenate([d[0] for d in D]));Y=torch.tensor(np.concatenate([d[1] for d in D]),dtype=torch.float32);print(X.shape,Y.sum(0))
mu,sd=X.mean(0),X.std(0).clamp(min=.05);X=((X-mu)/sd).clamp(-6,6);out=[]
for k in range(3):
    torch.manual_seed(k);net=torch.nn.Sequential(torch.nn.Linear(80,64),torch.nn.LeakyReLU(.01),torch.nn.Dropout(.2),torch.nn.Linear(64,32),torch.nn.LeakyReLU(.01),torch.nn.Dropout(.1),torch.nn.Linear(32,5));E=30;B=512;n=len(X);o=torch.optim.AdamW(net.parameters(),2e-3,weight_decay=2e-2);sc=torch.optim.lr_scheduler.OneCycleLR(o,5e-3,total_steps=E*(n//B+1))
    for ep in range(E):
        pm=torch.randperm(n);tot=0
        for i in range(0,n,B):j=pm[i:i+B];o.zero_grad();l=torch.nn.functional.binary_cross_entropy_with_logits(net(X[j]+.1*torch.randn(len(j),80)),Y[j]);l.backward();o.step();sc.step();tot+=float(l)*len(j)
    print(k,tot/n);out+=[mu,sd]+[t for q in(0,3,6) for t in(net[q].weight.detach(),net[q].bias.detach())]
np.concatenate([[3]]+[t.numpy().ravel() for t in out]).astype('<f4').tofile('models/drums.bin')
