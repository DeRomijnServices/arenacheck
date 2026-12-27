import numpy as np, json, math, sys
from sim import *
def arch(h=16.0,spring=('T0','T12'),y0=0.0,dx=4,diag=1,shape=2.0):
    joints={};mem=[]
    xs=[4.0*i for i in range(1,12)]
    names=[]
    for i,x in enumerate(xs):
        y=y0+(h-y0)*(1-abs((x-24)/24)**shape)
        joints['A%d'%(i+1)]=[round(x,1),round(y,1)];names.append('A%d'%(i+1))
    ch=[spring[0]]+names+[spring[1]]
    for a,b in zip(ch,ch[1:]):mem.append((a,b,'strut'))
    for i in range(1,12):
        mem.append(('A%d'%i,'T%d'%i,'cable'))
        for d in range(1,diag+1):
            if 1<=i+d<=11:mem.append(('A%d'%i,'T%d'%(i+d),'cable'))
            if 1<=i-d<=11:mem.append(('A%d'%i,'T%d'%(i-d),'cable'))
    return joints,mem
def expand(mem,cnt):
    beams=[];own=[]
    for i,(a,b,cl) in enumerate(mem):
        s,w,c=cnt[i]
        for _ in range(s):beams.append((a,b,'steel'));own.append(i)
        for _ in range(w):beams.append((a,b,'wood'));own.append(i)
        for _ in range(c):beams.append((a,b,'cable'));own.append(i)
    return beams,np.array(own)
def choose(cl,L,T,C,woodmax=6):
    if cl=='cable':return (0,0,max(1,math.ceil(T/100-1e-9)))
    cs=min(200,6000/L/L);cw=min(40,1000/L/L)
    best=None
    for a in range(0,12):
        for b in range(0,woodmax+1):
            if a+b==0:continue
            if a and b:
                capT=200*a+25*b;e=min(cs/80000,cw/10000);capC=e*(80000*a+10000*b)
            elif a:capT=200*a;capC=cs*a
            else:capT=40*b;capC=cw*b
            if capT>=T and capC>=C:
                co=5*a+b+0.001*(a+b)
                if best is None or co<best[0]:best=(co,(a,b,0))
    return best[1] if best else (12,0,0)
def size(joints,mem,W,margin=1.03,iters=12,woodmax=6):
    cnt=[choose(cl,5,1,1,woodmax) for a,b,cl in mem]
    for it in range(iters):
        beams,own=expand(mem,cnt)
        mT,mC,ratio,maxd,L=analyze(joints,beams,W)
        mT=mT[12:];mC=mC[12:];L=L[12:]
        new=[]
        for i,(a,b,cl) in enumerate(mem):
            sel=own==i
            # group force: scale by ratio need
            T=mT[sel].sum();C=mC[sel].sum()
            new.append(choose(cl,L[sel][0],T*margin,C*margin,woodmax))
        if new==cnt:break
        cnt=new
    beams,own=expand(mem,cnt)
    mT,mC,ratio,maxd,L=analyze(joints,beams,W)
    return cnt,beams,cost(joints,beams),ratio.max(),maxd
def best(joints,mem,lo=100,hi=1500,**kw):
    res=None
    while hi-lo>4:
        W=(lo+hi)//2
        cnt,beams,co,r,d=size(joints,mem,W,**kw)
        ok=co<=800 and len(beams)<=150 and r<=1.0 and d<0.9
        if ok:lo=W;res=(W,cnt,beams,co,r,d)
        else:hi=W
    return res
def save(joints,beams,fn='bridge.json'):
    used={n for b in beams for n in b[:2]}
    json.dump({'joints':{k:v for k,v in joints.items() if k in used},'beams':[list(b) for b in beams]},open(fn,'w'))
if __name__=='__main__':
    for h in (12,16):
        for sh in (2.0,):
            for dg in (1,2):
                j,m=arch(h=h,diag=dg,shape=sh)
                r=best(j,m)
                print(h,sh,dg,r and (r[0],len(r[2]),round(r[3],1),round(r[4],3),round(r[5],3)),flush=True)
                if r and h==16 and dg==1:save(j,r[2])
