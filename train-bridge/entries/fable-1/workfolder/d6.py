from sim import *
import sys,itertools
def build(f,d1,d2,hm,sh=2.0):
    J={};M=[]
    for i in range(1,12):
        x=4*i;y=round(f*(1-abs((x-24)/24)**sh),1);J['A%d'%i]=[x,y]
    ch=['T0']+['A%d'%i for i in range(1,12)]+['T12']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',1])
    for i in range(1,12):M.append(['A%d'%i,'T%d'%i,hm,1])
    for i in range(1,12):
        # outward diag (to deck joint nearer wall), inward diag
        lo,hi=(d1,d2) if i<=6 else (d2,d1)
        if i>1:M.append(['A%d'%i,'T%d'%(i-1),lo if i!=6 else d1,1])
        if i<11:M.append(['A%d'%i,'T%d'%(i+1),hi if i!=6 else d1,1])
    return J,M
best=(251,)
out=open('d6.log','w')
for f,(d1,d2),hm,sh in itertools.product([5,6,7,8,10],[('wood','wood'),('wood','cable'),('cable','wood')],['cable','wood'],[2.0,1.6,2.5]):
    for W in range(220,700,20):
        J,M=build(f,d1,d2,hm,sh);b=B(J,M);b.size(W,its=10)
        r,um=b.ratio(W);c=b.cost();nb=sum(m[3] for m in b.m[12:])
        ok=c<=800 and max(r)<=1 and um<1 and nb<=150
        print(f,d1,d2,hm,sh,W,round(c,1),round(max(r),3),round(um,3),nb,ok,file=out,flush=True)
        if ok and W>best[0]: best=(W,f,d1,d2,hm,sh);b.dump(J,'best.json');print(best,c,file=out,flush=True)
        if c>800: break
print(best,file=out)
