import json, sys
from sim import validate, evalb
def cheb(x,y):
    # distance outside the 9..14 square
    dx=max(9-x,x-14,0); dy=max(9-y,y-14,0)
    return max(dx,dy)
def gen(rings=4, ringmat=None, wallz1='stone', inner='iron', outer='stone', top=('iron',), z2ring='stone', z2inner=None, z3=None, round_=False):
    B={}
    ringmat=ringmat or ['stone']*rings
    for x in range(24):
        for y in range(24):
            k=cheb(x,y)
            if round_:
                dx=max(9-x,x-14,0); dy=max(9-y,y-14,0)
                if dx>0 and dy>0: k=dx+dy-1 if dx+dy-1>=1 else 1
            if 1<=k<=rings: B[(x,y,0)]=ringmat[k-1]
            if cheb(x,y)==1 and wallz1 and not (x in(8,15) and y in(8,15)): B[(x,y,1)]=wallz1
    for x in range(9,15):
        for y in range(9,15):
            if 11<=x<=12 and 11<=y<=12:
                for i,m in enumerate(top): B[(x,y,2+i)]=m
                continue
            isin = 10<=x<=13 and 10<=y<=13
            m = inner if isin else outer
            if m:
                B[(x,y,1)]=m
                m2 = (z2inner or z2ring) if isin else z2ring
                if m2:
                    B[(x,y,2)]=m2
                    if z3 and isin: B[(x,y,3)]=z3
    bl=[{'x':c[0],'y':c[1],'z':c[2],'type':t} for c,t in sorted(B.items(), key=lambda kv:(kv[0][2],kv[1]!='iron'))]
    return bl
if __name__=='__main__':
    cfgs={
     'a':dict(),
     'b':dict(rings=3),
     'c':dict(rings=4,z2ring=None),
     'd':dict(rings=4,inner='stone',top=('stone','stone','stone')),
     'e':dict(rings=4,round_=True),
     'f':dict(rings=5,round_=True,inner='stone',top=('stone','stone')),
     'g':dict(rings=5,round_=True),
     'h':dict(rings=4,round_=True,z3='stone'),
     'i':dict(rings=3,round_=True,z3='stone',top=('iron','stone')),
    }
    for k in sys.argv[1:]:
        bl=gen(**cfgs[k])
        try: c=validate(bl)
        except AssertionError as e: print(k,'invalid',e); continue
        print(k,'cost',c,'score',evalb(bl,30))
        json.dump({'blocks':bl},open('fort_%s.json'%k,'w'))
