import numpy as np, json, math, sys
MAT={'wood':(1,0.05,40,40,1000,10000),'steel':(5,0.1,200,200,6000,80000),'cable':(1.5,0.02,100,0,0,20000),'track':(0,0.25,150,150,None,80000)}
FIX={'T0':(0,0),'T12':(48,0),'L1':(0,-4),'R1':(48,-4),'L2':(0,-8),'R2':(48,-8),'LB':(-12,0),'RB':(60,0)}
def build(joints,beams):
    # beams: list of (a,b,mat)
    P=dict(FIX)
    for i in range(1,12):P['T%d'%i]=(4.0*i,0.0)
    for k,v in joints.items():P[k]=(round(v[0],1),round(v[1],1))
    free=[n for n in P if n not in FIX]
    idx={n:i for i,n in enumerate(free)}
    el=[('T%d'%i,'T%d'%(i+1),'track') for i in range(12)]+list(beams)
    return P,free,idx,el
def analyze(joints,beams,W,carw=None,detail=False):
    P,free,idx,el=build(joints,beams)
    n=len(free)*2;m=len(el)
    L=np.zeros(m);c=np.zeros(m);s=np.zeros(m);EA=np.zeros(m);lt=np.zeros(m);lc=np.zeros(m);cab=np.zeros(m,bool)
    dofs=np.full((m,4),-1)
    f0=np.zeros(n)
    for e,(a,b,mt) in enumerate(el):
        xa,ya=P[a];xb,yb=P[b];l=math.hypot(xb-xa,yb-ya);L[e]=l;c[e]=(xb-xa)/l;s[e]=(yb-ya)/l
        pr,wt,T,C,bk,ea=MAT[mt];EA[e]=ea;lt[e]=T;lc[e]=C if bk is None else min(C,bk/l/l) if mt!='cable' else 0
        cab[e]=mt=='cable'
        for j,nd in enumerate((a,b)):
            if nd in idx:
                dofs[e,2*j]=2*idx[nd];dofs[e,2*j+1]=2*idx[nd]+1;f0[2*idx[nd]+1]-=wt*l/2
    B=np.zeros((m,n))
    for e in range(m):
        v=(-c[e],-s[e],c[e],s[e])
        for j in range(4):
            if dofs[e,j]>=0:B[e,dofs[e,j]]=v[j]
    k=EA/L
    if carw is None:carw=[(W-12)/4.0]*4
    ax=[6,6]+[w/2 for w in carw for _ in (0,1)]
    F=np.zeros((22,n))
    for p in range(22):
        F[p]=f0
        for i in range(10):
            j=p-i
            if 1<=j<=11:F[p,2*idx['T%d'%j]+1]-=ax[i]
    maxT=np.zeros(m);maxC=np.zeros(m);maxd=0
    act=np.ones(m,bool)
    for p in range(22):
        for it in range(60):
            kk=np.where(act,k,k*1e-8)
            K=(B.T*kk)@B
            u=np.linalg.solve(K,F[p])
            d=B@u
            new=act.copy()
            new[cab&act&(d*k<-1e-7)]=False
            new[cab&~act&(d*k>1e-7)]=True
            if (new==act).all():break
            act=new
        N=kk*d
        maxT=np.maximum(maxT,N);maxC=np.maximum(maxC,-N);maxd=max(maxd,np.abs(u).max())
    ratio=np.maximum(maxT/lt,np.where(lc>0,maxC/np.maximum(lc,1e-9),0))
    return maxT,maxC,ratio,maxd,L
def cost(joints,beams):
    P,free,idx,el=build(joints,beams)
    return sum(MAT[mt][0]*math.hypot(P[a][0]-P[b][0],P[a][1]-P[b][1]) for a,b,mt in beams)
