import json
B=[]
def add(x,y,z,t='stone'):
    if 0<=x<24 and 0<=y<24 and 0<=z<10 and not (11<=x<=12 and 11<=y<=12 and z<=1) and not (z==0 and 9<=x<=14 and 9<=y<=14):
        if (x,y,z) not in {(b['x'],b['y'],b['z']) for b in B}:
            B.append(dict(x=x,y=y,z=z,type=t))
# four concentric ram walls
for r in range(4,9):
    lo,hi=12-r,11+r
    for x in range(lo,hi+1):
        for y in range(lo,hi+1):
            if x in (lo,hi) or y in (lo,hi): add(x,y,0)
# raised inner wall and flat roof
lo,hi=8,15
for x in range(9,15):
    for y in range(9,15):
        if not (11<=x<=12 and 11<=y<=12): add(x,y,1,'wood' if (x+y)%2==0 else 'stone')
for x in range(lo,hi+1):
    for y in range(lo,hi+1):
        if x in (lo,hi) or y in (lo,hi): add(x,y,1)
for x in range(8,16):
    for y in range(8,16): add(x,y,2)
json.dump({'blocks':B},open('fort.json','w'))
print(len(B),sum({'wood':1,'stone':3,'iron':14}[b['type']] for b in B))
