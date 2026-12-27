import numpy as np, json, math, sys
MAT={'wood':(1,0.05,40,40,1000,10000),'steel':(5,0.1,200,200,6000,80000),'cable':(1.5,0.02,100,0,None,20000)}
FIX={'T0':(0,0),'T12':(48,0),'L1':(0,-4),'R1':(48,-4),'L2':(0,-8),'R2':(48,-8),'LB':(-12,0),'RB':(60,0)}
class Br:
    def __init__(s,joints,beams):
        s.names=['T%d'%i for i in range(13)]+['L1','R1','L2','R2','LB','RB']+list(joints)
        P={('T%d'%i):(4.0*i,0.0) for i in range(13)}; P.update(FIX)
        for k,v in joints.items(): P[k]=(round(v[0],1),round(v[1],1))
        s.P=np.array([P[n] for n in s.names],float); s.idx={n:i for i,n in enumerate(s.names)}
        s.free=np.array([n not in FIX for n in s.names])
        dof=-np.ones((len(s.names),2),int); c=0
        for i in range(len(s.names)):
            if s.free[i]: dof[i]=(c,c+1); c+=2
        s.dof=dof; s.nd=c
        bl=[(i,i+1,'track') for i in range(12)]+[(s.idx[a],s.idx[b],m) for a,b,m in beams]
        s.bi=np.array([b[0] for b in bl]); s.bj=np.array([b[1] for b in bl]); s.mat=[b[2] for b in bl]
        d=s.P[s.bj]-s.P[s.bi]; s.L=np.hypot(d[:,0],d[:,1]); s.c=d/s.L[:,None]
        nb=len(bl); s.nb=nb
        s.EA=np.zeros(nb); s.lt=np.zeros(nb); s.lc=np.zeros(nb); s.w=np.zeros(nb); s.cab=np.zeros(nb,bool); s.cost=0
        for k,m in enumerate(s.mat):
            if m=='track': s.EA[k]=80000; s.lt[k]=s.lc[k]=150; s.w[k]=0.25*s.L[k]
            else:
                pr,w,lt,lc,bk,ea=MAT[m]; s.EA[k]=ea; s.lt[k]=lt; s.w[k]=w*s.L[k]; s.cost+=pr*s.L[k]
                s.lc[k]=0 if m=='cable' else min(lc,bk/s.L[k]**2); s.cab[k]=(m=='cable')
        # B matrix: elongation = B u
        B=np.zeros((nb,s.nd))
        for k in range(nb):
            for n,sg in ((s.bi[k],-1),(s.bj[k],1)):
                if dof[n,0]>=0: B[k,dof[n,0]]=sg*s.c[k,0]; B[k,dof[n,1]]=sg*s.c[k,1]
        s.B=B; s.k=s.EA/s.L
    def solve(s,alive,slack,axl):
        # axl: dict joint index->load ; returns forces,u,slack
        f=np.zeros(s.nd)
        for k in range(s.nb):
            if alive[k]:
                for n in (s.bi[k],s.bj[k]):
                    if s.dof[n,1]>=0: f[s.dof[n,1]]-=s.w[k]/2
        for n,p in axl.items():
            if s.dof[n,1]>=0: f[s.dof[n,1]]-=p
        slack=slack.copy()
        for it in range(200):
            kk=np.where(alive&~slack,s.k,s.k*1e-8)
            K=(s.B.T*kk)@s.B
            try: u=np.linalg.solve(K,f)
            except Exception: return None,None,slack
            e=s.B@u; F=s.k*e
            ch=False
            for k in np.where(s.cab&alive)[0]:
                if not slack[k] and F[k]<-1e-7: slack[k]=True; ch=True
                elif slack[k] and F[k]>1e-7: slack[k]=False; ch=True
            if not ch: break
        F=np.where(alive&~slack,F,0)
        return F,u,slack
def axles(W,k):
    n=W-20; ld=[0]*5
    for c in range(4): ld[4-c]=(n+3-c)//4
    aw=[6,6]+[ (2+ld[c])/2 for c in (1,1,2,2,3,3,4,4)]
    return {k-j:aw[j] for j in range(10) if 0<=k-j<=12}
def envelope(b,W):
    """max tension, max compression per beam, max disp over positions, no breaking"""
    alive=np.ones(b.nb,bool); slack=np.zeros(b.nb,bool)
    mt=np.zeros(b.nb); mc=np.zeros(b.nb); md=0
    for k in range(22):
        F,u,slack=b.solve(alive,slack,axles(W,k))
        if F is None: return None
        mt=np.maximum(mt,F); mc=np.maximum(mc,-F); md=max(md,abs(u).max())
    return mt,mc,md
def ratio(b,W):
    r=envelope(b,W); 
    if r is None: return 99,None
    mt,mc,md=r
    rt=np.maximum(mt/b.lt, np.where(mc>1e-9, mc/np.maximum(b.lc,1e-12),0))
    return max(rt.max(), md),rt
def score(b,W0=20,verbose=True):
    alive=np.ones(b.nb,bool); slack=np.zeros(b.nb,bool); best=0
    for W in range(W0,2001):
        for k in range(22):
            ax=axles(W,k)
            while True:
                F,u,slack=b.solve(alive,slack,ax)
                if F is None or abs(u).max()>1.00001: return best
                r=np.where(F>0,F/b.lt,np.where(F<0,-F/np.maximum(b.lc,1e-12),0))
                r=np.where(alive,r,0)
                if r.max()<=1.00001: break
                j=int(np.argmax(r>=r.max()*(1-1e-12)))
                if verbose: print('W',W,'pos',k,'break',j-12,b.mat[j],r[j])
                if j<12: return best
                alive[j]=False
        best=W
    return best
