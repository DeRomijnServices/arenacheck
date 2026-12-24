import json, random, math, sys
from collections import deque
COST={'wood':1,'stone':3,'iron':14}; STR={'wood':30,'stone':80,'iron':240}
def incore(x,y,z): return 11<=x<=12 and 11<=y<=12 and z<=1
def support(bl):
    best={}
    dq=deque()
    for c in bl:
        x,y,z=c
        if z==0 or (z==2 and 11<=x<=12 and 11<=y<=12):
            best[c]=0; dq.append(c)
    while dq:
        c=dq.popleft(); s=best[c]; x,y,z=c
        u=(x,y,z+1)
        if u in bl and best.get(u,9)>s: best[u]=s; dq.appendleft(u)
        if s<2:
            for d in ((1,0),(-1,0),(0,1),(0,-1)):
                n=(x+d[0],y+d[1],z)
                if n in bl and best.get(n,9)>s+1: best[n]=s+1; dq.append(n)
    return best
def validate(blocks):
    bl={}
    cost=0
    for b in blocks:
        c=(b['x'],b['y'],b['z'])
        assert 0<=c[0]<24 and 0<=c[1]<24 and 0<=c[2]<10,c
        assert not incore(*c),c
        assert c not in bl,c
        if c[2]==0: assert not(9<=c[0]<=14 and 9<=c[1]<=14),c
        bl[c]=b['type']; cost+=COST[b['type']]
    s=support(bl)
    assert len(s)==len(bl), [c for c in bl if c not in s][:5]
    assert cost<=1000,cost
    return cost
def edge(rng):
    e=rng.randrange(4); p=rng.uniform(0.5,23.5)
    return [(p,0.0),(p,24.0),(0.0,p),(24.0,p)][e]
def cells_arc(rng,sd):
    sx,sy=edge(rng); h=rng.uniform(3,9)
    tx=12+rng.gauss(0,sd); ty=12+rng.gauss(0,sd)
    a=4*h-2.5; b=3-4*h
    out=[]; last=None; N=600
    for i in range(1,3*N):
        t=i/N
        z=0.5+a*t+b*t*t
        if z<0: break
        x=sx+t*(tx-sx); y=sy+t*(ty-sy)
        if not(0<=x<24 and 0<=y<24):
            if t>0.5: break
            continue
        c=(int(x),int(y),int(z))
        if c[2]>9: continue
        if c!=last: out.append(c); last=c
    return out
def cells_ram(rng):
    sx,sy=edge(rng); tx=rng.uniform(11.1,12.9); ty=rng.uniform(11.1,12.9)
    out=[]; last=None; N=600
    for i in range(1,N+1):
        t=i/N; x=sx+t*(tx-sx); y=sy+t*(ty-sy)
        if not(0<=x<24 and 0<=y<24): continue
        c=(int(x),int(y),0)
        if c!=last: out.append(c); last=c
    return out
def siege(blocks,seed,verbose=False):
    rng=random.Random(seed)
    typ={(b['x'],b['y'],b['z']):b['type'] for b in blocks}
    order=[(b['x'],b['y'],b['z']) for b in blocks]
    hp={c:STR[t] for c,t in typ.items()}
    money=1000-sum(COST[t] for t in typ.values())
    core=100.0
    def prune():
        s=support(hp)
        for c in [c for c in hp if c not in s]: del hp[c]
    def strike(path,dmg):
        nonlocal core
        for c in path:
            if incore(*c):
                core-=dmg; return
            if c in hp:
                if hp[c]>dmg: hp[c]-=dmg; return
                dmg-=hp[c]; del hp[c]; prune()
                if dmg<=0: return
    for n in range(1,41):
        shots=['b']*(4+n)+(['f']*n if n%2==0 else [])
        rng.shuffle(shots)
        c0=core
        for s in shots:
            if s=='b': strike(cells_arc(rng,1.6),60+6*n)
            else:
                p=cells_arc(rng,2.4)
                for c in p:
                    if incore(*c): break
                    if c in hp:
                        if typ[c]=='wood':
                            burn=[c]; seen={c}; q=deque([c])
                            while q and len(burn)<8:
                                x,y,z=q.popleft()
                                for d in ((0,0,1),(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,-1)):
                                    m=(x+d[0],y+d[1],z+d[2])
                                    if m in hp and typ[m]=='wood' and m not in seen and len(burn)<8:
                                        seen.add(m); burn.append(m); q.append(m)
                            for m in burn: del hp[m]
                            prune()
                        break
            if core<=0: break
        cb=core
        if core>0 and n%3==0:
            for _ in range(2): strike(cells_ram(rng),200+20*n)
        if verbose: print(n,'boulder',c0-cb,'ram',cb-core,'money',money,'blocks',len(hp))
        if core<=0: return n-1
        for c in order:
            if c not in hp and money>=COST[typ[c]]:
                x,y,z=c
                if z==0 or (z==2 and 11<=x<=12 and 11<=y<=12) or (x,y,z-1) in hp:
                    hp[c]=STR[typ[c]]; money-=COST[typ[c]]
    return 40
def evalb(blocks,n=40):
    r=[siege(blocks,s) for s in range(n)]
    return sum(r)/len(r)
if __name__=='__main__':
    f=sys.argv[1] if len(sys.argv)>1 else 'fort.json'
    blocks=json.load(open(f))['blocks']
    print('cost',validate(blocks))
    r=[siege(blocks,s) for s in range(40)]
    print(sum(r)/len(r),sorted(r))
    if len(sys.argv)>2: siege(blocks,int(sys.argv[2]),True)
