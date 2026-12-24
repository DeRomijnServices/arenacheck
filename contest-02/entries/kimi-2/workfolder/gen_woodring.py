import json,sys
b=[]
thick=int(sys.argv[1]) if len(sys.argv)>1 else 4
layers=int(sys.argv[2]) if len(sys.argv)>2 else 3
lo=9-thick; hi=14+thick
for y in range(lo,hi+1):
 for x in range(lo,hi+1):
  if not (9<=x<=14 and 9<=y<=14):
   b.append({'x':x,'y':y,'z':0,'type':'stone'})
# A cheap fifth ram-catching course; the stone canopy shields it from most fire.
if thick==4 and layers==3:
 for y in range(4,20):
  for x in range(4,20):
   if x in (4,19) or y in (4,19):
    b.append({'x':x,'y':y,'z':0,'type':'wood'})
# Four two-block columns make the full 6x6 slab supported and repairable.
for x,y in ((8,9),(8,14),(15,9),(15,14)):
 for z in (1,2):
  b.append({'x':x,'y':y,'z':z,'type':'stone'})
for z in range(2,2+layers):
 for y in range(9,15):
  for x in range(9,15):
   b.append({'x':x,'y':y,'z':z,'type':'stone'})
json.dump({'blocks':b},open('fort.json','w'))
cost=sum(1 if q['type']=='wood' else 3 for q in b);print(len(b),cost,1000-cost)
