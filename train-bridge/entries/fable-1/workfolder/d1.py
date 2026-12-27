from sim import *
import sys
def build(f=16.0):
    J={};M=[]
    ys={}
    for i in range(1,12):
        x=4*i;y=round(f*(1-((x-24)/24)**2),1);J['A%d'%i]=[x,y]
    ch=['T0']+['A%d'%i for i in range(1,12)]+['T12']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',1])
    for i in range(1,12):M.append(['A%d'%i,'T%d'%i,'cable',1])
    for i in range(1,12):
        if i>1:M.append(['A%d'%i,'T%d'%(i-1),'cable',1])
        if i<11:M.append(['A%d'%i,'T%d'%(i+1),'cable',1])
    return J,M
for W in [int(a) for a in sys.argv[1:]]:
    J,M=build();b=B(J,M);b.size(W)
    r,um=b.ratio(W)
    print(W,round(b.cost(),1),'maxr',round(max(r),3),'u',round(um,3),sum(m[3] for m in b.m[12:]))
    print([m[3] for m in b.m[12:]])
    if '-w' in sys.argv: pass
