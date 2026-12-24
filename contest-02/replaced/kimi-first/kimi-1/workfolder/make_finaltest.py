import json
B=[]; seen=set()
def add(x,y,z,t='stone'):
 if (x,y,z) not in seen:
  seen.add((x,y,z));B.append({'x':x,'y':y,'z':z,'type':t})
for r in range(4,8):
 lo,hi=12-r,11+r
 for x in range(lo,hi+1):
  for y in range(lo,hi+1):
   if x in (lo,hi) or y in (lo,hi):add(x,y,0)
for x in range(4,20):
 for y in range(4,20):
  if ((x in (4,19) and 10<=y<=13) or (y in (4,19) and 10<=x<=13)):add(x,y,0)
add(4,14,0)
for z in range(1,6):
 for x in range(8,16):
  for y in range(8,16):
   if x in (8,15) or y in (8,15):add(x,y,z)
for z in range(2,6):
 for x in (11,12):
  for y in (11,12):add(x,y,z)
json.dump({'blocks':B},open('fort.json','w'))
print(len(B),sum(3 for b in B))
