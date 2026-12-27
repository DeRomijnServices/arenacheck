from sim import *
from d2b import build
J,M=build(12,2,'cable','cable');b=B(J,M)
for p in [0,1,5,11,21]:
    ld={}
    for a in range(10):
        j=p-a
        if 0<=j<=12: ld['T%d'%j]=30
    F,u=b.solve(ld);print(p,u,np.round(F[12:],0))
