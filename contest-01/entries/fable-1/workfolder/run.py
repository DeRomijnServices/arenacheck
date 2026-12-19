import sys, json
from sim import *
def design(ground, a, b, up='stone'):
    # ground: list of types for rings 1..k at z=0 ; shell radius a, height above core b, for z>=1
    out=[]
    k=len(ground)
    for x in range(24):
        for y in range(24):
            r=int(max(abs(x-11.5),abs(y-11.5))-.5)
            if r==0:
                for z in range(2,2+b): out.append((z-1,z,x,y,up))
                continue
            if r<=k and ground[r-1]: out.append((r,0,x,y,ground[r-1]))
            if r<=a:
                for z in range(1,2+b): out.append((max(r,z-1),z,x,y,up))
    out.sort()
    return [{'x':x,'y':y,'z':z,'type':t} for _,z,x,y,t in out]
S,I,Wd='stone','iron','wood'
cands={
 'g3s_a2b2':([S,S,S],2,2),
 'g4s_a2b2':([S,S,S,S],2,2),
 'g5s_a2b2':([S,S,S,S,S],2,2),
 'i_s3_a2b2':([I,S,S,S],2,2),
 'i_s2_a2b2':([I,S,S],2,2),
 'ii_a2b2':([I,I],2,2),
 'i_s2_a2b1':([I,S,S],2,1),
 'i_s2_a1b1':([I,S,S],1,1),
 'i_s2_a1b2':([I,S,S],1,2),
 'i_s2_w3_a2b2':([I,S,S,Wd,Wd,Wd],2,2),
 's3_w5_a2b2':([S,S,S,Wd,Wd,Wd,Wd,Wd],2,2),
 'i_w8_a2b2':([I,S,Wd,Wd,Wd,Wd,Wd,Wd,Wd,Wd],2,2),
}
if __name__=='__main__':
    best=None
    for name,(g,a,b) in cands.items():
        bl=design(g,a,b)
        try: c=valid(bl)
        except AssertionError as e: print(name,'invalid',e); continue
        s=score(bl); print(name,c,s)
        if best is None or s>best[0]: best=(s,bl,name)
    json.dump({'blocks':best[1]},open('fort.json','w')); print('saved',best[2])
