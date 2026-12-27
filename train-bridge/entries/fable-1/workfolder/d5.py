from sim import *
def build(f,dm):
    J={};M=[]
    for i in range(1,12):
        x=4*i;y=round(f*(1-((x-24)/24)**2),1);J['A%d'%i]=[x,y]
    ch=['T0']+['A%d'%i for i in range(1,12)]+['T12']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',1])
    for i in range(1,12):M.append(['A%d'%i,'T%d'%i,'cable',1])
    for i in range(1,12):
        if i>1:M.append(['A%d'%i,'T%d'%(i-1),dm,1])
        if i<11:M.append(['A%d'%i,'T%d'%(i+1),dm,1])
    return J,M
best=None
for f in [6,8,10,12]:
    for W in range(150,800,50):
        J,M=build(f,'wood');b=B(J,M);b.size(W,its=12)
        r,um=b.ratio(W);c=b.cost();nb=sum(m[3] for m in b.m[12:])
        ok=c<=800 and max(r)<=1 and um<1 and nb<=150
        print(f,W,round(c,1),round(max(r),3),round(um,3),nb,ok,flush=True)
        if ok and (best is None or W>best[0]): best=(W,f);b.dump(J)
        if c>800: break
print(best)
