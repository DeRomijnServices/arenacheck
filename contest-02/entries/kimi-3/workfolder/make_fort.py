import json
b=[]
# Four-cell-thick stone ground rampart.
for x in range(5,19):
 for y in range(5,19):
  if not (9<=x<=14 and 9<=y<=14):
   b.append({'x':x,'y':y,'z':0,'type':'stone'})
# Perimeter columns support a complete, corner-covering lower lid.
for x in range(8,16):
 for y in range(8,16):
  if x in (8,15) or y in (8,15):
   b.append({'x':x,'y':y,'z':1,'type':'stone'})
for x in range(8,16):
 for y in range(8,16):
  central=x in (11,12) and y in (11,12)
  b.append({'x':x,'y':y,'z':2,'type':'iron' if central else 'stone'})
# A second core-supported lid over the highest-probability impact area.
cells=[(x,y) for x in range(9,15) for y in range(9,15) if min(abs(x-cx)+abs(y-cy) for cx in (11,12) for cy in (11,12))<=2]
for x,y in cells:
 central=x in (11,12) and y in (11,12)
 b.append({'x':x,'y':y,'z':3,'type':'iron' if central else 'stone'})
json.dump({'blocks':b},open('fort.json','w'))
print(len(b),sum({'wood':1,'stone':3,'iron':14}[q['type']] for q in b))
