import json
B=[]
def a(x,y,z,t):B.append(dict(x=x,y=y,z=z,type=t))
for z in range(2,6):
  for x in (11,12):
    for y in (11,12): a(x,y,z,"stone")
R=range(9,15)
for r,t in ((8,"iron"),(7,"stone")):
  for i in R:
    for p in ((r,i),(23-r,i),(i,r),(i,23-r)): a(*p,0,t)
for x in range(9,15):
  for y in range(9,15):
    dx=max(11-x,x-12,0);dy=max(11-y,y-12,0)
    if 0<dx+dy<=2: a(x,y,2,"stone")
json.dump({"blocks":B},open("fort.json","w"))
