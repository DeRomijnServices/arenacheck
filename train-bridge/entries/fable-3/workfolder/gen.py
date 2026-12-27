import numpy as np, json, math, sys
from sim import *
def arch_nodes(n,H,y0=-8):
    xs=np.linspace(0,48,4001); ys=y0+(H-y0)*(1-(xs-24)**2/576)
    s=np.concatenate([[0],np.cumsum(np.hypot(np.diff(xs),np.diff(ys)))])
    t=np.linspace(0,s[-1],n+1)[1:-1]
    return [(round(float(np.interp(v,s,xs)),1),round(float(np.interp(v,s,ys)),1)) for v in t]
def build(n,H,cnt,y0=-8,nh=2):
    A=arch_nodes(n,H,y0); joints={'A%d'%(i+1):list(p) for i,p in enumerate(A)}
    ends={-8:('L2','R2'),-4:('L1','R1'),0:('T0','T12')}[y0]
    chain=[ends[0]]+list(joints)+[ends[1]]
    groups=[]  # (a,b,mat)
    for i in range(n): groups.append((chain[i],chain[i+1],'steel'))
    pairs=set()
    for t in range(1,12):
        tx=4.0*t
        for i in sorted(range(len(A)),key=lambda i:(math.hypot(A[i][0]-tx,A[i][1]),i))[:nh]: pairs.add((t,i))
    for i in range(len(A)):
        for t in sorted(range(1,12),key=lambda t:(math.hypot(A[i][0]-4.0*t,A[i][1]),t))[:nh]: pairs.add((t,i))
    for t,i in sorted(pairs):
        L=math.hypot(A[i][0]-4.0*t,A[i][1])
        if L<0.5: continue
        groups.append(('T%d'%t,'A%d'%(i+1),'wood'))
    beams=[]; gi=[]
    for g,(a,b,m) in enumerate(groups):
        c=cnt[g] if cnt is not None else 1
        for _ in range(c): beams.append([a,b,m]); gi.append(g)
    return joints,beams,groups,gi
def design(n,H,W,y0=-8,nh=2,iters=6,verbose=False):
    cnt=None
    for it in range(iters):
        joints,beams,groups,gi=build(n,H,cnt,y0,nh)
        b=Br(joints,beams)
        r=envelope(b,W)
        if r is None: return None
        mt,mc,md=r
        new=[0]*len(groups); tot=np.zeros(len(groups)); cap=np.zeros(len(groups))
        for k in range(12,b.nb):
            g=gi[k-12]; tot[g]+=max(mt[k]/b.lt[k], mc[k]/max(b.lc[k],1e-9) if mc[k]>1e-6 else 0)
        new=[min(12,max(1,int(math.ceil(t*1.0-1e-3)))) for t in tot]
        if verbose: print(it,b.cost,len(beams),md,max(mt[:12].max(),mc[:12].max()),new)
        if new==cnt: break
        cnt=new
    joints,beams,groups,gi=build(n,H,cnt,y0,nh)
    return joints,beams,Br(joints,beams)
if __name__=='__main__':
    n=int(sys.argv[1]);H=float(sys.argv[2]);W=int(sys.argv[3]);y0=int(sys.argv[4]) if len(sys.argv)>4 else -8
    j,be,b=design(n,H,W,y0,verbose=True)
    print('cost',b.cost,'beams',len(be),'ratio',ratio(b,W)[0])
