from sim import *
import sys
def build(f,ns,dm,hm):
    J={};M=[]
    for i in range(1,12):
        x=4*i;y=round(f*(1-((x-24)/24)**2),1);J['A%d'%i]=[x,y]
    ch=['T0']+['A%d'%i for i in range(1,12)]+['T12']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',ns])
    for i in range(1,12):M.append(['A%d'%i,'T%d'%i,hm,1])
    for i in range(1,12):
        if i<=6 and i>1:M.append(['A%d'%i,'T%d'%(i-1),dm,1])
        if i>=6 and i<11:M.append(['A%d'%i,'T%d'%(i+1),dm,1])
    return J,M
def main():
  pass
best=None
for f in [8,10,12,14,16]:
  for dm in ['wood','cable']:
    for W in range(200,900,50):
        J,M=build(f,1,dm,'cable');b=B(J,M);b.size(W)
        r,um=b.ratio(W);c=b.cost()
        ok=c<=800 and max(r)<=1 and um<1
        if ok: print(f,dm,W,round(c,1),round(max(r),3),round(um,3),sum(m[3] for m in b.m[12:]),flush=True)
        if ok and (best is None or W>best[0]): best=(W,f,dm);b.dump(J)
print(best)
