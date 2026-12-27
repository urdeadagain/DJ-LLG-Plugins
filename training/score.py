import numpy as np,mir_eval,sys,collections,warnings;warnings.filterwarnings('ignore')
def load(f):
    try:a=np.loadtxt(f,ndmin=2)
    except Exception:a=np.zeros((0,4))
    return a if a.size else np.zeros((0,4))
def one(ref,est,drum=False,off=False):
    if not len(est):return 0,0,0
    h=lambda p:440*2**((p-69)/12)
    p,r,f,_=mir_eval.transcription.precision_recall_f1_overlap(ref[:,:2],h(ref[:,2]),est[:,:2],h(est[:,2]),onset_tolerance=.05,offset_ratio=.2 if off else None);return p,r,f
if __name__=='__main__':
    lst=[l.split('|') for l in open(sys.argv[1]).read().split('\n') if l];ns=int(sys.argv[2]) if len(sys.argv)>2 else 1;D=collections.defaultdict(lambda:[[] for _ in range(ns)]);lag=collections.defaultdict(list)
    for w,m,o in lst:
        R=load(w[:-3]+'ref')
        for k in range(ns):
            E=load(o+(f'.{k}' if ns>1 else ''));D[m][k].append(one(R,E)+(one(R,E,off=True)[2],))
            if k==0:
                for s,e,p,v in R:
                    z=E[(E[:,2]==p)&(abs(E[:,0]-s)<.05)]
                    if len(z):lag[m].append(z[0,0]-s)
    for m in D:
        print(f'{m:8s}',' | '.join('P%.2f R%.2f F%.3f fo%.2f'%tuple(np.mean(x,0)) for x in D[m]),' lag ms %.1f'%(1e3*np.median(lag[m]) if lag[m] else 0))
