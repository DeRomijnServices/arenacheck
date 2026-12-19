import json
b={}
def add(x,y,z,t):
 if 11<=x<=12 and 11<=y<=12 and z<=1:return
 b[x,y,z]=dict(x=x,y=y,z=z,type=t)
# 10x10 ground pad, inner iron ring
for x in range(8,16):
 for y in range(8,16):add(x,y,0,'stone')
for x in range(10,14):
 for y in range(10,14):
  if x in (10,13) or y in (10,13):add(x,y,0,'iron')
# inner stone shell
for x in range(10,14):
 for y in range(10,14):
  if x in (10,13) or y in (10,13):add(x,y,1,'stone')
  add(x,y,2,'stone')
# outer stone shell
for z in (1,2):
 for x in range(9,15):
  for y in range(9,15):
   if x in (9,14) or y in (9,14):add(x,y,z,'stone')
for x in range(9,15):
 for y in range(9,15):add(x,y,3,'wood')
# Stone rain and fire shield above the wooden energy-absorbing roof
for x in range(9,15):
 for y in range(9,15):add(x,y,4,'stone')
blocks=sorted(b.values(),key=lambda q:(q['z'],max(abs(q['x']-11.5),abs(q['y']-11.5))))
json.dump({'blocks':blocks},open('fort.json','w'))
c={'wood':1,'stone':3,'iron':14}
print(len(blocks),sum(c[q['type']] for q in blocks))
