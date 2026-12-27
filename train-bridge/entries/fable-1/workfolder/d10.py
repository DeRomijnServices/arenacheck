from sim import *
from d7b import build
import itertools,time,math
t0=time.time()
def run(f,sh,W):
    r_=build(f,'wood','wood',sh,-8)
    if r_ is None: return None
    J,M=r_
    for k in range(12): M.append([M[k][0],M[k][1],'wood',0])
    b=B(J,M);nm=len(M)
    for it in range(10):
        mt,mc,um=b.env(W);chg=False
        for k in range(nm):
            j=12+k;n=b.m[j][3]
            if k<12:
                jw=12+nm-12+k;Ft=mc[j]+mc[jw];ls=b.lc[j];bestc=None
                for m in range(0,5):
                    nn=max(1,math.ceil((Ft*1.003-ls/8*m)/ls-1e-9))
                    if Ft/(8*nn+m)>b.lc[jw]: continue
                    c=5*nn+m
                    if bestc is None or c<bestc[0]: bestc=(c,nn,m)
                if (bestc[1],bestc[2])!=(n,b.m[jw][3]): b.m[j][3]=bestc[1];b.m[jw][3]=bestc[2];chg=True
            elif k<nm-12:
                need=max(mt[j]/b.lt[j],mc[j]/b.lc[j] if b.lc[j]>0 else 0)
                nn=max(1,math.ceil(need-1e-9))
                if nn!=n:b.m[j][3]=nn;chg=True
        if not chg:break
    r,um=b.ratio(W);c=b.cost();nb=sum(m[3] for m in b.m[12:])
    return b,J,c,max(r),um,nb
best=(474,);out=open('d11.log','w')
for f,sh in itertools.product([13,13.5,14,14.5,15,15.5,16,17],[1.3,1.4,1.5,1.6,1.7]):
    if time.time()-t0>80: break
    for W in range(466,560,3):
        q=run(f,sh,W)
        if q is None: break
        b,J,c,r,um,nb=q
        ok=c<=800 and r<=0.9995 and um<1 and nb<=150
        print(f,sh,W,round(c,1),round(r,4),ok,file=out,flush=True)
        if ok and W>best[0]: best=(W,f,sh);b.dump(J,'best11.json');print(best,c,file=out,flush=True)
        if c>840: break
print('done',best,file=out)
