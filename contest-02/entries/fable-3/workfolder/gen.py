import json,sys
R=int(sys.argv[1]); slabs=int(sys.argv[2]); top=int(sys.argv[3])
B={}
def d(x,y):
    dx=max(9-x,x-14,0); dy=max(9-y,y-14,0); return dx+dy
for x in range(24):
    for y in range(24):
        r=d(x,y)
        if 1<=r<=R: B[(x,y,0)]='stone'
        if r==1: B[(x,y,1)]='stone'
        if r==0:
            core = 11<=x<=12 and 11<=y<=12
            if not core: B[(x,y,1)]='stone'
            for z in range(2,2+slabs): B[(x,y,z)]='stone'
            if core:
                for z in range(2+slabs,2+slabs+top): B[(x,y,z)]='stone'
c={'wood':1,'stone':3,'iron':14}
ks=sorted(B,key=lambda k:(k[2],abs(k[0]-11.5)+abs(k[1]-11.5)))
print(sum(c[B[k]] for k in ks),file=sys.stderr)
json.dump({'blocks':[{'x':k[0],'y':k[1],'z':k[2],'type':B[k]} for k in ks]},open('fort.json','w'))
