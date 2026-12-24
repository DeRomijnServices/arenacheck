from run2 import b2
from sim import *
S=[('ring',8,1),('ring',9,1),('ring',10,1)]
V={'c4':(4,S+[('roof',9,2),('roof',9,3)]),
 'h4':(4,S+[('roof',9,2),('roof',9,3),('roof',10,4)]),
 'm4':(4,S+[('roof',9,2),('roof',9,3),('roof',11,4)])}
best=None
for k,(R,p) in V.items():
    d=b2(R,p)
    try: c=valid(d)
    except AssertionError as e: print(k,'INVALID',e); continue
    m=sum(siege(d,s) for s in range(100,140))/40
    print(k,c,m)
    if not best or m>best[0]: best=(m,k,d)
print(best[:2]); save(best[2])
