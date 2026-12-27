from sim import *
from d7b import build
import itertools,time
t0=time.time()
best=(430,);out=open('d9.log','w')
for f,sh in itertools.product([12,12.5,13,13.5,14,14.5,15,16],[1.9,2.05,2.2,2.4,2.7]):
    if time.time()-t0>100: break
    for W in range(410,600,5):
        r_=build(f,'wood','wood',sh,-8)
        if r_ is None: break
        J,M=r_;b=B(J,M);b.size(W,its=10)
        r,um=b.ratio(W);c=b.cost();nb=sum(m[3] for m in b.m[12:])
        ok=c<=800 and max(r)<=1 and um<1 and nb<=150
        print(f,sh,W,round(c,1),round(max(r),3),ok,file=out,flush=True)
        if ok and W>best[0]: best=(W,f,sh);b.dump(J,'best9.json');print(best,c,file=out,flush=True)
        if c>830: break
print('done',best,file=out)
