import json
b={}
def add(x,y,z,t):
 if 11<=x<=12 and 11<=y<=12 and z<=1:return
 b[x,y,z]=dict(x=x,y=y,z=z,type=t)
# Ground ram defence: 8x8 pad, iron inner belt
for x in range(8,16):
 for y in range(8,16):add(x,y,0,'stone')
for x in range(10,14):
 for y in range(10,14):
  if x in (10,13) or y in (10,13):add(x,y,0,'iron')
# Inner low stone bunker, roof directly above core
for x in range(10,14):
 for y in range(10,14):
  if x in (10,13) or y in (10,13):add(x,y,1,'stone')
  add(x,y,2,'stone')
# Middle wooden shell
for z in (1,2):
 for x in range(9,15):
  for y in range(9,15):
   if x in (9,14) or y in (9,14):add(x,y,z,'wood')
for x in range(9,15):
 for y in range(9,15):add(x,y,3,'wood')
# Outer stone shell
for z in (1,2,3):
 for x in range(8,16):
  for y in range(8,16):
   if x in (8,15) or y in (8,15):add(x,y,z,'stone')
for x in range(8,16):
 for y in range(8,16):add(x,y,4,'stone')
# Repair bottom-up, and inner before outer at each level
blocks=sorted(b.values(),key=lambda q:(q['z'], max(abs(q['x']-11.5),abs(q['y']-11.5))))
json.dump({'blocks':blocks},open('fort.json','w'))
c={'wood':1,'stone':3,'iron':14}
print(len(blocks),sum(c[q['type']] for q in blocks))
