import json,sys
# Usage: gen.py GROUND_RINGS ROOF_LAYERS FULL_Z1(0/1) [START]
nrings=int(sys.argv[1]) if len(sys.argv)>1 else 3
nroof=int(sys.argv[2]) if len(sys.argv)>2 else 1
full=int(sys.argv[3]) if len(sys.argv)>3 else 1
start=int(sys.argv[4]) if len(sys.argv)>4 else 8
B=[]
def add(x,y,z,t='stone'):
    if not (0<=x<24 and 0<=y<24 and 0<=z<10): raise ValueError((x,y,z))
    if 11<=x<=12 and 11<=y<=12 and z<=1: raise ValueError('core')
    if z==0 and 9<=x<=14 and 9<=y<=14: raise ValueError('clear')
    B.append({'x':x,'y':y,'z':z,'type':t})
def ring(a,b,z,t='stone'):
    for x in range(a,b+1):
        for y in range(a,b+1):
            if x in (a,b) or y in (a,b): add(x,y,z,t)
# Concentric independent ground screens, outside-in for easy replacement.
for i in reversed(range(nrings)):
    a=start-i; ring(a,23-a,0)
# First storey supports the roof; interior infill also makes it replaceable.
if full:
    for x in range(start,24-start):
        for y in range(start,24-start):
            if not (11<=x<=12 and 11<=y<=12): add(x,y,1)
else: ring(start,23-start,1)
for z in range(2,2+nroof):
    for x in range(start,24-start):
        for y in range(start,24-start): add(x,y,z)
assert len({(b['x'],b['y'],b['z']) for b in B})==len(B)
cost=sum({'wood':1,'stone':3,'iron':14}[b['type']] for b in B)
print(len(B),cost,file=sys.stderr)
assert cost<=1000
json.dump({'blocks':B},open('fort.json','w'))
