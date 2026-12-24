import json
B=[]
def add(x,y,z,t='stone'):B.append({'x':x,'y':y,'z':z,'type':t})
def ring(a,z=0,t='stone'):
 b=23-a
 for x in range(a,b+1):
  for y in range(a,b+1):
   if x in (a,b) or y in (a,b):add(x,y,z,t)
# Two cheap outer sacrificial ram screens, then three stone screens.
ring(4,0,'wood');ring(5,0,'wood')
for a in (6,7,8):ring(a)
ring(8,1)
for z in (2,3):
 for x in range(8,16):
  for y in range(8,16):add(x,y,z)
for x in range(10,14):
 for y in range(10,14):add(x,y,4)
cost=sum(1 if b['type']=='wood' else 3 for b in B)
print(len(B),cost)
assert cost<=1000
json.dump({'blocks':B},open('fort.json','w'))
