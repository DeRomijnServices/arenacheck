import json,sys
# args: R0 (rings at z=0), R1 (rings at z=1), R2 (rings at z=2), H (tower top z), IR (iron rings at z=0)
L=list(map(int,sys.argv[1].split(",")));H,IR=int(sys.argv[2]),int(sys.argv[3]);R0=L[0]
def ring(x,y):
    dx=max(10-x,x-13,-1)+1; dy=max(10-y,y-13,-1)+1
    return max(dx,dy)
B=[];cost=0
C={'wood':1,'stone':3,'iron':14}
def add(x,y,z,t):
    global cost
    B.append(dict(x=x,y=y,z=z,type=t));cost+=C[t]
for r in range(1,6):
  for z in range(len(L)):
    lim=L[z]
    if r>lim: continue
    for x in range(24):
      for y in range(24):
        if ring(x,y)==r:
            corner = not (11<=x<=12 or 11<=y<=12)
            t='stone'
            if z==0 and r<=IR and not (r==1 and corner): t='iron'
            add(x,y,z,t)
  if r==1:
    for z in range(2,H+1):
      for x in (11,12):
        for y in (11,12): add(x,y,z,'stone')
json.dump({'blocks':B},open('fort.json','w'))
print(len(B),cost)
