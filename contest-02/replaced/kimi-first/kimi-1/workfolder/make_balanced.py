import json
B=[];seen=set()
def add(x,y,z,t='stone'):
 if (x,y,z) not in seen:
  seen.add((x,y,z));B.append({'x':x,'y':y,'z':z,'type':t})
for r in range(4,9):
 lo,hi=12-r,11+r
 for x in range(lo,hi+1):
  for y in range(lo,hi+1):
   if x in (lo,hi) or y in (lo,hi):add(x,y,0)
for z in range(1,4):
 for x in range(8,16):
  for y in range(8,16):
   if x in (8,15) or y in (8,15):add(x,y,z)
for x in range(10,14):
 for y in range(10,14):add(x,y,2)
json.dump({'blocks':B},open('fort.json','w'))
print(len(B),len(B)*3)
