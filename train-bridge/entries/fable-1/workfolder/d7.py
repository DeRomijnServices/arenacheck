from sim import *
import sys,itertools
def build(f,d1,d2,sh=2.0,y0=-8):
    J={};M=[]
    for i in range(1,12):
        x=4*i;y=round(y0+f*(1-abs((x-24)/24)**sh),1)
        if abs(y)<0.5: return None
        J['A%d'%i]=[x,y]
    ch=['L2' if y0==-8 else 'L1']+['A%d'%i for i in range(1,12)]+['R2' if y0==-8 else 'R1']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',1])
    for i in range(1,12):
        y=J['A%d'%i][1]
        M.append(['A%d'%i,'T%d'%i,'cable' if y>0 else ('wood' if y>=-5 else 'steel'),1])
    for i in range(1,12):
        lo,hi=(d1,d2) if i<=6 else (d2,d1)
        y=J['A%d'%i][1]
        if y<0: lo=hi='wood'
        M.append(['A%d'%i,'T%d'%(i-1),lo if i!=6 else d1,1])
        M.append(['A%d'%i,'T%d'%(i+1),hi if i!=6 else d1,1])
    return J,M
best=(281,)
out=open('d7.log','w')
for y0,f,(d1,d2),sh in itertools.product([-8,-4],[5,7,9,11,13,16,20],[('wood','wood'),('wood','cable')],[2.0,1.6,2.5]):
    if f+y0<-0.5 and d2=='cable': continue
    for W in range(200,900,25):
        r_=build(f,d1,d2,sh,y0)
        if r_ is None: break
        J,M=r_;b=B(J,M);b.size(W,its=10)
        r,um=b.ratio(W);c=b.cost();nb=sum(m[3] for m in b.m[12:])
        ok=c<=800 and max(r)<=1 and um<1 and nb<=150
        print(y0,f,d1,d2,sh,W,round(c,1),round(max(r),3),round(um,3),nb,ok,file=out,flush=True)
        if ok and W>best[0]: best=(W,y0,f,d1,d2,sh);b.dump(J,'best7.json');print(best,c,file=out,flush=True)
        if c>800: break
print('done',best,file=out)
