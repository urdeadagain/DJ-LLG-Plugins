import numpy as np,torch,sys,glob,collections
from score import load
torch.manual_seed(0);I=61
def lab(w,m,o):
    try:F=np.fromfile(o+'.feat','<f4').reshape(-1,64)
    except FileNotFoundError:return None
    R=load(w[:-3]+'ref');y=np.zeros(len(F));ds=np.zeros(len(F));de=np.zeros(len(F));me=np.zeros(len(F));miss=0;tol=.13 if m=='Strings' else .09
    for s,e,p,v in R:
        i=np.flatnonzero((F[:,2]==p)&(abs(F[:,0]-s)<tol)&(y==0))
        if not len(i):miss+=1;continue
        j=i[np.argmin(abs(F[i,0]-s)-.02*np.minimum(1,F[i,3]))]   # nearest, tie-break on attack strength
        y[j]=1;ds[j]=s-F[j,0]
        # the end belongs to the last fragment of the note
        k=np.flatnonzero((F[:,2]==p)&(F[:,0]>=F[j,0])&(F[:,0]<e-.02));q=k[-1] if len(k) else j;de[q]=e-F[q,1];me[q]=1
    return F[:,3:],y,ds,de,me,miss,len(R),m
def read(fs):return [r for f in fs for l in open(f) if l.strip() for r in [lab(*l.strip().split('|'))] if r is not None]
tr=read(sorted(glob.glob('bench/train5*.txt')));dv=read(['bench/dev.txt'])
for n,S in(('train',tr),('dev',dv)):
    M=collections.defaultdict(lambda:[0,0,0]);
    for r in S:M[r[7]][0]+=r[5];M[r[7]][1]+=r[6];M[r[7]][2]+=len(r[1])
    print(n,{m:(f'missed {a/b:.3f}',f'cands/note {c/b:.1f}') for m,(a,b,c) in M.items()})
def cat(S,i):return torch.tensor(np.concatenate([r[i] for r in S]),dtype=torch.float32)
X,Y,DS,DE,ME=[cat(tr,i) for i in range(5)];x,yv,dsv,dev,mev=[cat(dv,i) for i in range(5)]
# balance so each instrument counts equally
g=np.concatenate([np.full(len(r[1]),r[7]) for r in tr]);cn=collections.Counter(g);W=torch.tensor([len(g)/len(cn)/cn[k] for k in g],dtype=torch.float32)
mu=X.mean(0);sd=X.std(0).clamp(min=.05);nz=lambda q:((q-mu)/sd).clamp(-6,6);X=nz(X);x=nz(x);out=[]
K=4
for k in range(K):
    torch.manual_seed(k);net=torch.nn.Sequential(torch.nn.Linear(I,96),torch.nn.LeakyReLU(.01),torch.nn.Dropout(.15),torch.nn.Linear(96,48),torch.nn.LeakyReLU(.01),torch.nn.Dropout(.1),torch.nn.Linear(48,3))
    E=14;n=len(X);B=2048;opt=torch.optim.AdamW(net.parameters(),3e-3,weight_decay=1e-2);sch=torch.optim.lr_scheduler.OneCycleLR(opt,6e-3,total_steps=E*(n//B+1))
    def loss(q,y,ds,de,me,w):
        z=net(q);l=torch.nn.functional.binary_cross_entropy_with_logits(z[:,0],y,reduction='none');a=torch.nn.functional.smooth_l1_loss(z[:,1],ds/.05,reduction='none')*y;b=torch.nn.functional.smooth_l1_loss(z[:,2],(de/.1).clamp(-4,4),reduction='none')*me;return ((l+.5*a+.25*b)*w).mean()
    for ep in range(E):
        net.train();pm=torch.randperm(n)
        for i in range(0,n,B):
            j=pm[i:i+B];q=X[j]+.05*torch.randn(len(j),I);opt.zero_grad();loss(q,Y[j],DS[j],DE[j],ME[j],W[j]).backward();opt.step();sch.step()
    net.eval()
    with torch.no_grad():z=net(x);print(k,'dev loss',float(loss(x,yv,dsv,dev,mev,torch.ones(len(x)))),'acc',float(((z[:,0]>0)==(yv>0)).float().mean()),'ds err ms',float((z[:,1]*.05-dsv)[yv>0].abs().median()*1e3),'raw',float(dsv[yv>0].abs().median()*1e3))
    out+=[mu,sd]+[t for l in(0,3,6) for t in(net[l].weight.detach(),net[l].bias.detach())]
np.concatenate([[K]]+[t.numpy().ravel() for t in out]).astype('<f4').tofile('models/checker.bin')
