import random, math, json, sys
COST={'wood':1,'stone':3,'iron':14}; STR={'wood':30,'stone':80,'iron':240}
def incore(x,y,z): return 11<=x<=12 and 11<=y<=12 and 0<=z<=1
def supported(hp):
    st={}
    order=sorted(hp,key=lambda c:c[2])
    for c in order:
        x,y,z=c
        if z==0 or (z==2 and 11<=x<=12 and 11<=y<=12): st[c]=0
    ch=True
    while ch:
        ch=False
        for c in order:
            x,y,z=c; b=st.get(c,9)
            d=st.get((x,y,z-1),9)
            if d<b: b=d
            for n in ((x+1,y,z),(x-1,y,z),(x,y+1,z),(x,y-1,z)):
                d=st.get(n,9)+1
                if d<b: b=d
            if b<st.get(c,9) and b<=2: st[c]=b; ch=True
    return st
def prune(hp):
    st=supported(hp)
    for c in list(hp):
        if c not in st: del hp[c]
def edge(r):
    e=r.randrange(4); p=r.uniform(0.5,23.5)
    return [(0,p),(24,p),(p,0),(p,24)][e]
def arc(r,sd):
    sx,sy=edge(r); h=r.uniform(3,9)
    tx=12+r.gauss(0,sd); ty=12+r.gauss(0,sd)
    a=3-4*h; b=4*h-2.5
    L=math.hypot(tx-sx,ty-sy); ds=0.03/max(L,1+abs(b)+2*abs(a))
    cells=[]; last=None; t=0
    while True:
        z=a*t*t+b*t+0.5
        if z<0: break
        x=sx+(tx-sx)*t; y=sy+(ty-sy)*t
        c=(int(math.floor(x)),int(math.floor(y)),int(math.floor(z)))
        if c!=last:
            last=c
            if 0<=c[0]<24 and 0<=c[1]<24 and c[2]<10: cells.append(c)
        t+=ds
    return cells
def ramp(r):
    sx,sy=edge(r); tx=r.uniform(11.1,12.9); ty=r.uniform(11.1,12.9)
    cells=[];last=None
    for i in range(2001):
        t=i/2000; c=(int(sx+(tx-sx)*t),int(sy+(ty-sy)*t),0)
        if c!=last:
            last=c
            if c[0]<24 and c[1]<24: cells.append(c)
    return cells
def strike(hp,typ,cells,dmg,core):
    for c in cells:
        if incore(*c): return core-dmg
        if c in hp:
            if hp[c]>dmg: hp[c]-=dmg; return core
            dmg-=hp[c]; del hp[c]; prune(hp)
            if dmg<=0: return core
    return core
def siege(blocks,seed,verbose=False):
    r=random.Random(seed)
    typ={(b[0],b[1],b[2]):b[3] for b in blocks}
    hp={c:STR[t] for c,t in typ.items()}
    money=1000-sum(COST[t] for t in typ.values()); core=100
    for n in range(1,41):
        shots=['b']*(4+n)+(['f']*n if n%2==0 else [])
        r.shuffle(shots)
        for s in shots:
            if s=='b':
                core=strike(hp,typ,arc(r,1.6),60+6*n,core)
            else:
                for c in arc(r,2.4):
                    if incore(*c): break
                    if c in hp:
                        if typ[c]=='wood':
                            q=[c];seen={c}
                            i=0
                            while i<len(q) and len(q)<8:
                                x,y,z=q[i];i+=1
                                for nb in ((x,y,z+1),(x+1,y,z),(x-1,y,z),(x,y+1,z),(x,y-1,z),(x,y,z-1)):
                                    if nb in hp and typ[nb]=='wood' and nb not in seen and len(q)<8:
                                        seen.add(nb);q.append(nb)
                            for k in q: del hp[k]
                            prune(hp)
                        break
            if core<=0: return n-1
        if n%3==0:
            for _ in range(2):
                core=strike(hp,typ,ramp(r),200+20*n,core)
                if core<=0: return n-1
        for b in blocks:
            c=(b[0],b[1],b[2]); t=b[3]
            if c not in hp and money>=COST[t]:
                x,y,z=c
                if z==0 or incore(x,y,z-1) or (x,y,z-1) in hp:
                    hp[c]=STR[t]; money-=COST[t]
        if verbose: print(n,money,core,len(hp))
    return 40
def evalb(blocks,N=30):
    return sum(siege(blocks,s) for s in range(N))/N
def check(blocks):
    typ={(b[0],b[1],b[2]):b[3] for b in blocks}
    assert len(typ)==len(blocks)
    for c in typ: assert not incore(*c) and 0<=c[0]<24 and 0<=c[1]<24 and 0<=c[2]<10
    assert len(supported(typ))==len(typ),'support'
    cost=sum(COST[t] for t in typ.values()); assert cost<=1000,cost
    return cost
def save(blocks):
    json.dump({'blocks':[{'x':b[0],'y':b[1],'z':b[2],'type':b[3]} for b in blocks]},open('fort.json','w'))
def shell(t,top,typf=lambda d,z:'stone'):
    bl=[]
    for z in range(0,2+top):
        for x in range(11-t,13+t):
            for y in range(11-t,13+t):
                if incore(x,y,z): continue
                d=max(abs(x-11.5),abs(y-11.5))-0.5
                bl.append((x,y,z,typf(d,z)))
    return bl
if __name__=='__main__':
    save(shell(2,2))
    for t in (1,2,3):
        for top in (1,2,3,4):
            b=shell(t,top)
            try: c=check(b)
            except AssertionError as e: print(t,top,'invalid',e); continue
            print(t,top,c,evalb(b,20),flush=True)
