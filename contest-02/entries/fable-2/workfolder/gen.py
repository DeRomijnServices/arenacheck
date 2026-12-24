import json,sys
a=sys.argv[1:]
TH=int(a[0]); DL=int(a[1]); WALL=int(a[2]); R2=a[3]; DM=a[4] if len(a)>4 else 'stone'
C={'wood':1,'stone':3,'iron':14}
B=[]
core=lambda x,y:11<=x<=12 and 11<=y<=12
for z in range(2,2+TH):
    for x in (11,12):
        for y in (11,12): B.append((x,y,z,'stone'))
def ring(lo,hi):
    return [(x,y) for x in range(lo,hi+1) for y in range(lo,hi+1) if x in(lo,hi) or y in(lo,hi)]
for x,y in ring(8,15): B.append((x,y,0,'iron'))
if R2!='none':
    for x,y in ring(7,16): B.append((x,y,0,R2))
for z in range(1,1+WALL):
    for x,y in ring(8,15): B.append((x,y,z,'stone'))
for z in range(2,2+DL):
    for d in (1,2):
        for x in range(9,15):
            for y in range(9,15):
                if core(x,y): continue
                dd=max(0,11-x,x-12)+max(0,11-y,y-12)
                if dd==d: B.append((x,y,z,DM))
json.dump({'blocks':[dict(x=x,y=y,z=z,type=t) for x,y,z,t in B]},open('fort.json','w'))
print(len(B),sum(C[b[3]] for b in B))
