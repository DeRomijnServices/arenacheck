from sim import *
from d2b import build
J,M=build(12,1,'wood','cable');b=B(J,M)
F,u=b.solve({})
print(u);print(np.round(F,1))
b.size(300);r,um=b.ratio(300);print(b.cost(),max(r),um);print([m[3] for m in b.m[12:]]);print(np.round(r,2))
