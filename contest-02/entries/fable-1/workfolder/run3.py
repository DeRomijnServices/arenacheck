from run2 import b2
from sim import *
S=[('ring',8,1),('ring',9,1),('ring',10,1)]
V={
 'c4':(4,S+[('roof',9,2),('roof',9,3)]),
 'h':(3,S+[('roof',9,2),('roof',9,3),('roof',10,4)]),
 'i':(3,S+[('ring',8,2),('roof',9,2),('roof',9,3)]),
 'j':(3,S+[('ring',8,2),('ring',8,3),('roof',9,2),('roof',9,3)]),
 'k':(3,S+[('ring',8,2),('roof',9,2),('roof',9,3),('roof',10,4)]),
 'l':(4,[('ring',8,1),('ring',9,1),('roof',9,2),('roof',9,3)]),
}
best=None
for k,(R,p) in V.items():
    d=b2(R,p)
    try: c=valid(d)
    except AssertionError as e: print(k,'INVALID',e); continue
    sc=[siege(d,s) for s in range(30)]
    m=sum(sc)/30
    print(k,c,m,sorted(sc))
    if not best or m>best[0]: best=(m,k,d)
print(best[:2]); save(best[2])
