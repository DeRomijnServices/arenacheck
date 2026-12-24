import json,sys
b=[]
# ground annulus four cells thick
for y in range(5,19):
 for x in range(5,19):
  if not (9<=x<=14 and 9<=y<=14):
   b.append({'x':x,'y':y,'z':0,'type':'stone'})
# inner vertical perimeter at z1, supporting a complete canopy
for y in range(8,16):
 for x in range(8,16):
  if x in (8,15) or y in (8,15):
   b.append({'x':x,'y':y,'z':1,'type':'stone'})
# matching z2 perimeter carries support sideways into the slab
for y in range(8,16):
 for x in range(8,16):
  if x in (8,15) or y in (8,15):
   b.append({'x':x,'y':y,'z':2,'type':'stone'})
# full 6x6, three layer canopy
for z in range(2,5):
 for y in range(9,15):
  for x in range(9,15):
   b.append({'x':x,'y':y,'z':z,'type':'stone'})
json.dump({'blocks':b},open('fort.json','w'))
print(len(b),len(b)*3,1000-len(b)*3)
