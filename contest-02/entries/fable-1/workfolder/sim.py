import random, math, json, sys
ST={'wood':30,'stone':80,'iron':240}; CO={'wood':1,'stone':3,'iron':14}
def incore(x,y,z): return 11<=x<=12 and 11<=y<=12 and z<=1
def supported(bl):
    s={}
    for (x,y,z) in sorted(bl,key=lambda c:c[2]):
        if z==0 or incore(x,y,z-1): s[(x,y,z)]=0
    ch=True
    while ch:
        ch=False
        for c in sorted(bl,key=lambda c:c[2]):
            x,y,z=c; best=s.get(c,9)
            if (x,y,z-1) in s: best=min(best,s[(x,y,z-1)])
            for d in ((1,0),(-1,0),(0,1),(0,-1)):
                n=(x+d[0],y+d[1],z)
                if n in s: best=min(best,s[n]+1)
            if best<=2 and best<s.get(c,9): s[c]=best; ch=True
    return s
def edge(r):
    e=r.randrange(4); p=r.uniform(.5,23.5)
    return [(p,0),(p,24),(0,p),(24,p)][e]
def path(r,sd):
    sx,sy=edge(r); H=r.uniform(3,9); tx=12+r.gauss(0,sd); ty=12+r.gauss(0,sd)
    a=4*H-2.5;b=3-4*H
    D=math.hypot(tx-sx,ty-sy); n=int(D*25)+1
    cells=[];last=None;i=0
    while True:
        t=i/n; h=.5+a*t+b*t*t
        if h<0: break
        c=(int(math.floor(sx+(tx-sx)*t)),int(math.floor(sy+(ty-sy)*t)),int(h))
        if c!=last: cells.append(c); last=c
        i+=1
    return cells
def siege(design,seed,verbose=False):
    r=random.Random(seed)
    cur={(b[0],b[1],b[2]):ST[b[3]] for b in design}
    typ={(b[0],b[1],b[2]):b[3] for b in design}
    money=1000-sum(CO[b[3]] for b in design); hp=100
    def shot(cells,dmg):
        nonlocal hp
        for c in cells:
            if incore(*c) and 0<=c[2]:
                hp-=dmg; return
            if c in cur:
                if cur[c]>dmg: cur[c]-=dmg; return
                dmg-=cur[c]; del cur[c]
                s=supported(cur)
                for k in list(cur):
                    if k not in s: del cur[k]
                if dmg<=0: return
    for n in range(1,41):
        for i in range(4+n):
            shot(path(r,1.6),60+6*n)
        if n%2==0:
            for i in range(n): path(r,2.4)
        if n%3==0:
            for i in range(2):
                sx,sy=edge(r); tx=r.uniform(11.1,12.9); ty=r.uniform(11.1,12.9)
                cells=[];last=None
                for i in range(1000):
                    t=i/1000; c=(int(sx+(tx-sx)*t),int(sy+(ty-sy)*t),0)
                    c=(min(c[0],23),min(c[1],23),0)
                    if c!=last: cells.append(c); last=c
                shot(cells,200+20*n)
        if hp<=0: return n-1
        for b in design:
            c=(b[0],b[1],b[2])
            if c not in cur and money>=CO[b[3]] and (c[2]==0 or incore(c[0],c[1],c[2]-1) or (c[0],c[1],c[2]-1) in cur):
                cur[c]=ST[b[3]]; money-=CO[b[3]]
    return 40
def valid(design):
    bl={(b[0],b[1],b[2]) for b in design}
    assert len(bl)==len(design)
    for x,y,z in bl:
        assert 0<=x<24 and 0<=y<24 and 0<=z<10 and not incore(x,y,z)
        assert not(z==0 and 9<=x<=14 and 9<=y<=14)
    s=supported(bl); assert len(s)==len(bl), [c for c in bl if c not in s][:5]
    cost=sum(CO[b[3]] for b in design); assert cost<=1000,cost
    return cost
def ring(r,z,t='stone'):
    lo,hi=r,23-r
    return [(x,y,z,t) for x in range(lo,hi+1) for y in range(lo,hi+1) if x in(lo,hi) or y in(lo,hi)]
def build(R=4,skirt=1,roof=(2,),roofr=(9,),roof2=None,wall2=0):
    d=[]
    # shield first (repair priority)
    if skirt:
        d+=ring(8,1)
        d+=ring(9,1)
        if skirt>1: d+=ring(10,1)
    if wall2: d+=ring(8,2)
    for z,rr in zip(roof,roofr):
        for q in range(11,rr-1,-1):
            for c in ring(q,z):
                d.append(c)
    # order: ground rings first for support
    g=[]
    for i in range(R): g+=ring(8-i,0)
    # put ring8 ground first, then shield, then rest
    return g[:28]+d+g[28:]
def score(d,N=20):
    return sum(siege(d,s) for s in range(N))/N
def save(d):
    json.dump({'blocks':[{'x':b[0],'y':b[1],'z':b[2],'type':b[3]} for b in d]},open('fort.json','w'))
if __name__=='__main__':
    for kw in [dict(R=4),dict(R=4,skirt=0,roofr=(10,)),dict(R=5),dict(R=4,roof=(2,3),roofr=(9,10)),dict(R=3),dict(R=4,skirt=2),dict(R=5,skirt=0,roofr=(10,))]:
        d=build(**kw)
        try: c=valid(d)
        except AssertionError as e: print(kw,'INVALID',e); continue
        print(kw,c,score(d))
