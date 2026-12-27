import numpy as np, json, math, sys
MAT={'wood':(1,0.05,40,40,1000,10000),'steel':(5,0.1,200,200,6000,80000),'cable':(1.5,0.02,100,0,0,20000),'track':(0,0.25,150,150,1e18,80000)}
FIX={'T0':(0,0),'T12':(48,0),'L1':(0,-4),'R1':(48,-4),'L2':(0,-8),'R2':(48,-8),'LB':(-12,0),'RB':(60,0)}
class B:
    def __init__(s,joints,members):
        # members: [a,b,mat,count]
        s.P=dict(FIX)
        for i in range(1,12): s.P['T%d'%i]=(4.0*i,0.0)
        for k,v in joints.items(): s.P[k]=(round(v[0],1),round(v[1],1))
        s.names=[n for n in s.P if n not in FIX]; s.idx={n:i for i,n in enumerate(s.names)}
        s.m=[['T%d'%i,'T%d'%(i+1),'track',1] for i in range(12)]+[list(x) for x in members]
        s.geo()
    def geo(s):
        s.L=[];s.c=[];s.lt=[];s.lc=[]
        for a,b,mt,n in s.m:
            (x1,y1),(x2,y2)=s.P[a],s.P[b];L=math.hypot(x2-x1,y2-y1);s.L.append(L);s.c.append(((x2-x1)/L,(y2-y1)/L))
            M=MAT[mt];s.lt.append(M[2]);s.lc.append(min(M[3],M[4]/L/L))
    def cost(s): return sum(MAT[mt][0]*L*n for (a,b,mt,n),L in zip(s.m,s.L))
    def solve(s,loads):
        N=len(s.names);f=np.zeros(2*N)
        for (a,b,mt,n),L in zip(s.m,s.L):
            w=MAT[mt][1]*L*n/2
            for q in (a,b):
                if q in s.idx:f[2*s.idx[q]+1]-=w
        for q,w in loads.items():
            if q in s.idx:f[2*s.idx[q]+1]-=w
        slack=[False]*len(s.m)
        for it in range(60):
            K=np.zeros((2*N,2*N))
            for j,((a,b,mt,n),L,(cx,cy)) in enumerate(zip(s.m,s.L,s.c)):
                if n==0: continue
                k=MAT[mt][5]*n/L*(1e-8 if slack[j] else 1)
                d=[];v=[]
                if a in s.idx:i=s.idx[a];d+=[2*i,2*i+1];v+=[-cx,-cy]
                if b in s.idx:i=s.idx[b];d+=[2*i,2*i+1];v+=[cx,cy]
                v=np.array(v);K[np.ix_(d,d)]+=k*np.outer(v,v)
            u=np.linalg.solve(K,f)
            F=[];ch=False
            for j,((a,b,mt,n),L,(cx,cy)) in enumerate(zip(s.m,s.L,s.c)):
                e=0
                if a in s.idx:i=s.idx[a];e-=cx*u[2*i]+cy*u[2*i+1]
                if b in s.idx:i=s.idx[b];e+=cx*u[2*i]+cy*u[2*i+1]
                fr=MAT[mt][5]*n/L*e
                if mt=='cable' and n>0:
                    if not slack[j] and fr<-1e-7: slack[j]=True;ch=True
                    elif slack[j] and fr>1e-7: slack[j]=False;ch=True
                    if slack[j]: fr=0
                F.append(fr)
            if not ch:break
        return np.array(F),np.abs(u).max()
    def env(s,W):
        k=W-20;car=[2+(k+c)//4 for c in range(4)]
        ax=[6,6]+[car[c]/2 for c in range(4) for _ in (0,1)]
        mt=np.zeros(len(s.m));mc=np.zeros(len(s.m));um=0
        for p in range(22):
            ld={}
            for a in range(10):
                j=p-a
                if 0<=j<=12: ld['T%d'%j]=ld.get('T%d'%j,0)+ax[a]
            F,u=s.solve(ld);um=max(um,u)
            mt=np.maximum(mt,F);mc=np.maximum(mc,-F)
        return mt,mc,um
    def ratio(s,W):
        mt,mc,um=s.env(W)
        r=[max(mt[j]/(s.lt[j]*n),mc[j]/(s.lc[j]*n) if s.lc[j]>0 else 0) if n>0 else 0 for j,(a,b,m_,n) in enumerate(s.m)]
        return r,um
    def size(s,W,its=25,minn=None):
        for it in range(its):
            mt,mc,um=s.env(W);chg=False
            for j in range(12,len(s.m)):
                n=s.m[j][3]
                if n==0: continue
                need=max(mt[j]/s.lt[j],mc[j]/s.lc[j] if s.lc[j]>0 else 0)
                nn=max(minn[j-12] if minn else 1,math.ceil(need*1.0-1e-9))
                if nn!=n:s.m[j][3]=nn;chg=True
            if not chg:break
    def dump(s,joints,fn='bridge.json'):
        beams=[]
        for a,b,mt,n in s.m[12:]:
            beams+=[[a,b,mt]]*n
        json.dump({'joints':joints,'beams':beams},open(fn,'w'));return len(beams)
