import json
b=[]
def add(x,y,z,t='stone'):
    if 11<=x<=12 and 11<=y<=12 and z<=1: return
    
    for q in b:
        if (q['x'],q['y'],q['z'])==(x,y,z): q['type']=t; return
    b.append(dict(x=x,y=y,z=z,type=t))
# Broad ground ram shield
for x in range(7,17):
 for y in range(7,17): add(x,y,0)
# Iron inner ram belt
for x in range(10,14):
 for y in range(10,14):
  if x in (10,13) or y in (10,13): add(x,y,0,'iron')
# Enclosing shell, six levels high
for z in range(1,6):
 for x in range(9,15):
  for y in range(9,15):
   if x in (9,14) or y in (9,14): add(x,y,z,'wood')
# Roof
for x in range(9,15):
 for y in range(9,15): add(x,y,6,'wood')
json.dump({'blocks':b},open('fort.json','w'))
print(len(b),sum({'wood':1,'stone':3,'iron':14}[q['type']] for q in b))

# inner stone shell
for z in range(1,5):
 for x in range(10,14):
  for y in range(10,14):
   if x in (10,13) or y in (10,13): add(x,y,z,'stone')
for x in range(10,14):
 for y in range(10,14): add(x,y,5,'stone')
# rewrite stone shell above wood in list but after grounds
json.dump({'blocks':b},open('fort.json','w'))
