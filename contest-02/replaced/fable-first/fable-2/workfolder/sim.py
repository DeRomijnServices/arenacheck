import random, math, json, sys
from collections import deque, Counter
COST={'wood':1,'stone':3,'iron':14}; STR={'wood':30,'stone':80,'iron':240}
def incore(c): return 11<=c[0]<=12 and 11<=c[1]<=12 and c[2]<=1
def supported(bl):
    dist={}
    dq=deque()
    for c in bl:
        if c[2]==0 or (c[2]==2 and 11<=c[0]<=12 and 11<=c[1]<=12):
            dist[c]=0; dq.append(c)
    while dq:
        c=dq.popleft(); d=dist[c]
        x,y,z=c
        u=(x,y,z+1)
        if u in bl and dist.get(u,9)>d:
            dist[u]=d; dq.appendleft(u)
        if d<2:
            for n in ((x+1,y,z),(x-1,y,z),(x,y+1,z),(x,y-1,z)):
                if n in bl and dist.get(n,9)>d+1:
                    dist[n]=d+1; dq.append(n)
    return dist
def validate(blocks):
    bl={}
    cost=0
    for b in blocks:
        c=(b['x'],b['y'],b['z'])
        assert 0<=c[0]<24 and 0<=c[1]<24 and 0<=c[2]<10,c
        assert not incore(c),c
        assert not (c[2]==0 and 9<=c[0]<=14 and 9<=c[1]<=14),c
        assert c not in bl,c
        bl[c]=b['type']; cost+=COST[b['type']]
    s=supported(bl)
    assert len(s)==len(bl),[c for c in bl if c not in s][:5]
    assert cost<=1000,cost
    return cost
def edge(rng):
    e=rng.randrange(4); u=rng.uniform(0.5,23.5)
    return [(u,0),(u,24),(0,u),(24,u)][e]
def path(rng,sd):
    sx,sy=edge(rng); h=rng.uniform(3,9)
    tx=12+rng.gauss(0,sd); ty=12+rng.gauss(0,sd)
    a=3-4*h; b=4*h-2.5
    L=math.hypot(tx-sx,ty-sy); dt=0.02/max(L,1)
    cells=[]; last=None; t=0
    while True:
        t+=dt
        z=0.5+b*t+a*t*t
        if z<0: break
        x=sx+t*(tx-sx); y=sy+t*(ty-sy)
        if not(0<=x<24 and 0<=y<24): break
        c=(int(x),int(y),int(z))
        if c!=last:
            cells.append(c); last=c
            if incore(c): break
    return cells
def rampath(rng):
    sx,sy=edge(rng); tx=rng.uniform(11.1,12.9); ty=rng.uniform(11.1,12.9)
    cells=[];last=None
    for i in range(1,2000):
        t=i/2000
        x=sx+t*(tx-sx); y=sy+t*(ty-sy)
        if not(0<=x<24 and 0<=y<24): continue
        c=(int(x),int(y),0)
        if c!=last:
            cells.append(c); last=c
            if incore(c): break
    return cells
def shoot(cells,dmg,hp):
    for c in cells:
        if incore(c): return dmg
        if c in hp:
            if hp[c]>dmg: hp[c]-=dmg; return 0
            dmg-=hp[c]; del hp[c]
            s=supported(hp)
            for k in list(hp):
                if k not in s: del hp[k]
            if dmg<=0: return 0
    return 0
def siege(blocks,seed,stats=None):
    rng=random.Random(seed)
    typ={(b['x'],b['y'],b['z']):b['type'] for b in blocks}
    order=[(b['x'],b['y'],b['z']) for b in blocks]
    hp={c:STR[t] for c,t in typ.items()}
    money=1000-sum(COST[t] for t in typ.values()); core=100
    for n in range(1,41):
        for i in range(4+n):
            d=shoot(path(rng,1.6),60+6*n,hp); core-=d
            if d and stats is not None: stats.append(('b',n))
        if n%3==0:
            for i in range(2):
                d=shoot(rampath(rng),200+20*n,hp); core-=d
                if d and stats is not None: stats.append(('r',n))
        if core<=0: return n-1
        for c in order:
            if c not in hp and money>=COST[typ[c]]:
                x,y,z=c
                if z==0 or (z==2 and 11<=x<=12 and 11<=y<=12) or (x,y,z-1) in hp:
                    hp[c]=STR[typ[c]]; money-=COST[typ[c]]
    return 40
def score(blocks,N=40,verbose=False):
    st=[]
    r=[siege(blocks,1000+s,st) for s in range(N)]
    if verbose:
        print(sorted(r)); print(Counter(k for k,n in st).most_common())
    return sum(r)/N

def ring(k,z=0,t='stone'):
    lo,hi=k,23-k
    out=[]
    for x in range(lo,hi+1):
        for y in range(lo,hi+1):
            if x in(lo,hi) or y in(lo,hi): out.append(dict(x=x,y=y,z=z,type=t))
    return out
def design(nr=4,zs=(1,2,3),lo=9,hi=14,wallz=1,t='stone',top=()):
    B=[]
    for i in range(nr): B+=ring(8-i)
    for z in range(1,wallz+1): B+=ring(8,z)
    for z in zs:
        for x in range(lo,hi+1):
            for y in range(lo,hi+1):
                c=(x,y,z)
                if not incore(c): B.append(dict(x=x,y=y,z=z,type=t))
    for z in top:
        for x in (11,12):
            for y in (11,12):
                B.append(dict(x=x,y=y,z=z,type=t))
    B.sort(key=lambda b:b['z'])
    return B
if __name__=='__main__':
    for kw in [dict(), dict(nr=5,zs=(1,2)), dict(nr=4,zs=(1,2)), dict(nr=4,zs=(2,),wallz=0), dict(nr=4,zs=(2,3),wallz=0),dict(nr=5,zs=(2,),wallz=0),dict(nr=4,zs=(2,),wallz=0,top=(3,4))]:
        try:
            B=design(**kw); c=validate(B)
        except AssertionError as e:
            print(kw,'INVALID',e); continue
        print(kw,c,score(B,20,True))
