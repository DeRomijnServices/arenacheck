import json
from gen import gen
from sim import validate, evalb
S='stone'
cf={
 'j':dict(rings=3,round_=True,inner=S,z3=S,top=(S,)*4),
 'k':dict(rings=3,round_=True,inner=S,z3=S,top=(S,)*7),
 'l':dict(rings=2,round_=True,inner=S,z3=S,top=(S,)*6),
 'm':dict(rings=3,round_=True,inner='iron',z2inner='iron',top=('iron',S,S)),
 'n':dict(rings=3,round_=True,inner=S,z3=S,top=('iron',S,S,S)),
 'o':dict(rings=4,round_=True,inner=S,z3=S,top=(S,)*3),
 'p':dict(rings=3,round_=True,inner=S,top=(S,)*3),
}
for k,c in cf.items():
    bl=gen(**c)
    try: co=validate(bl)
    except AssertionError as e: print(k,'invalid',e); continue
    print(k,co,evalb(bl,30),flush=True)
    json.dump({'blocks':bl},open('fort_%s.json'%k,'w'))
