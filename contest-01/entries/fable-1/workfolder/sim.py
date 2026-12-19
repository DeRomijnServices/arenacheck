import random, math, json, sys
from collections import deque
COST={'wood':1,'stone':3,'iron':14}; STR={'wood':30,'stone':80,'iron':240}
def incore(c): return 11<=c[0]<=12 and 11<=c[1]<=12 and c[2]<=1
def arc(rng,sd):
    e=rng.randrange(4); p=rng.uniform(.5,23.5)
    sx,sy=[(p,0),(p,24),(0,p),(24,p)][e]
    h=rng.uniform(3,9)
    tx=12+rng.gauss(0,sd); ty=12+rng.gauss(0,sd)
    a=3-4*h; b=4*h-2.5
    L=math.hypot(tx-sx,ty-sy); dt=0.03/max(L,1)
    path=[]; last=None; t=0
    while True:
        t+=dt
        z=a*t*t+b*t+.5
        if z<0: break
        x=sx+(tx-sx)*t; y=sy+(ty-sy)*t
        if not(0<=x<24 and 0<=y<24):
            if t>0.5: break
            continue
        if z>=10: continue
        c=(int(x),int(y),int(z))
        if c!=last:
            path.append(c); last=c
            if incore(c): break
    return path
def ram(rng):
    e=rng.randrange(4); p=rng.uniform(.5,23.5)
    sx,sy=[(p,0),(p,24),(0,p),(24,p)][e]
    tx=rng.uniform(11.1,12.9); ty=rng.uniform(11.1,12.9)
    path=[];last=None
    for i in range(1,1500):
        t=i/1500
        x=sx+(tx-sx)*t; y=sy+(ty-sy)*t
        if not(0<=x<24 and 0<=y<24): continue
        c=(int(x),int(y),0)
        if c!=last:
            path.append(c); last=c
            if incore(c): break
    return path
def gen(seed):
    rng=random.Random(seed); waves=[]
    for n in range(1,41):
        s=[('b',arc(rng,1.6)) for _ in range(4+n)]
        if n%2==0: s+=[('f',arc(rng,2.4)) for _ in range(n)]
        rng.shuffle(s)
        if n%3==0: s+=[('r',ram(rng)),('r',ram(rng))]
        waves.append(s)
    return waves
def support(B):
    dist={}
    dq=deque()
    for c in B:
        if c[2]==0 or (c[2]==2 and 11<=c[0]<=12 and 11<=c[1]<=12):
            dist[c]=0; dq.append(c)
    while dq:
        c=dq.popleft(); d=dist[c]
        x,y,z=c
        u=(x,y,z+1)
        if u in B and dist.get(u,9)>d:
            dist[u]=d; dq.appendleft(u)
        if d<2:
            for v in ((x+1,y,z),(x-1,y,z),(x,y+1,z),(x,y-1,z)):
                if v in B and dist.get(v,9)>d+1:
                    dist[v]=d+1; dq.append(v)
    for c in [c for c in B if c not in dist]: del B[c]
def valid(blocks):
    B={}
    for b in blocks:
        c=(b['x'],b['y'],b['z'])
        assert c not in B and not incore(c) and 0<=c[0]<24 and 0<=c[1]<24 and 0<=c[2]<10
        B[c]=1
    n=len(B); support(B); assert len(B)==n,'support'
    cost=sum(COST[b['type']] for b in blocks); assert cost<=1000,cost
    return cost
def siege(blocks,waves):
    order=[((b['x'],b['y'],b['z']),b['type']) for b in blocks]
    typ=dict(order)
    B={c:STR[t] for c,t in order}
    money=1000-sum(COST[t] for c,t in order); core=100
    for n,w in enumerate(waves,1):
        for kind,path in w:
            if kind=='f':
                for c in path:
                    if incore(c): break
                    if c in B:
                        if typ[c]=='wood':
                            burn=[c]; seen={c}; i=0
                            while i<len(burn) and len(burn)<8:
                                x,y,z=burn[i]; i+=1
                                for v in ((x,y,z+1),(x+1,y,z),(x-1,y,z),(x,y+1,z),(x,y-1,z),(x,y,z-1)):
                                    if v in B and typ[v]=='wood' and v not in seen and len(burn)<8:
                                        seen.add(v); burn.append(v)
                            for v in burn: del B[v]
                            support(B)
                        break
                continue
            d=(60+6*n) if kind=='b' else 200+20*n
            for c in path:
                if incore(c):
                    core-=d; break
                if c in B:
                    if B[c]>d: B[c]-=d; break
                    d-=B[c]; del B[c]; support(B)
                    if d<=0: break
            if core<=0: return n-1
        for c,t in order:
            if c not in B and money>=COST[t]:
                x,y,z=c
                if z==0 or (z==2 and 11<=x<=12 and 11<=y<=12) or (x,y,z-1) in B:
                    B[c]=STR[t]; money-=COST[t]
    return 40
W=None
def score(blocks,ns=12):
    global W
    if W is None: W=[gen(s) for s in range(30)]
    return sum(siege(blocks,w) for w in W[:ns])/ns
def box(a,b,typef=lambda r,z:'stone',keep=lambda x,y,z:True):
    out=[]
    for x in range(11-a,13+a):
        for y in range(11-a,13+a):
            for z in range(0,2+b):
                if incore((x,y,z)): continue
                if not keep(x,y,z): continue
                r=max(abs(x-11.5),abs(y-11.5))-.5
                out.append((max(r,z-1 if z>1 else 0),z,x,y,typef(r,z)))
    out.sort()
    return [{'x':x,'y':y,'z':z,'type':t} for _,z,x,y,t in out]
if __name__=='__main__':
    for a in (1,2,3):
        for b in (1,2,3,4,5):
            bl=box(a,b)
            try: c=valid(bl)
            except AssertionError as e: print(a,b,'invalid',e); continue
            print(a,b,c,score(bl))
