import json,sys
mode=sys.argv[1] if len(sys.argv)>1 else 'a'
b=[]
# Four-cell-thick stone ground annulus, inside edge x/y=9..14.
for y in range(3,21):
 for x in range(3,21):
  if not (9<=x<=14 and 9<=y<=14) and not (x in (3,4,19,20) and y in (3,4,19,20)):
   b.append({'x':x,'y':y,'z':0,'type':'stone'})
# Core-supported canopy, all cells within two horizontal support steps.
layers={'a':2,'b':3,'c':1}.get(mode,2)
for z in range(2,2+layers):
 for y in range(9,15):
  for x in range(9,15):
   if min(abs(x-cx)+abs(y-cy) for cx in (11,12) for cy in (11,12))<=2:
    b.append({'x':x,'y':y,'z':z,'type':'stone'})
json.dump({'blocks':b},open('fort.json','w'))
print(len(b),sum(3 for q in b),'cost; reserve',1000-3*len(b))
