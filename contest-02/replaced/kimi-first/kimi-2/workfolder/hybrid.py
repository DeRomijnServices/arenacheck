import json,sys
# Three ram rings and a solid walled 8x8 bunker, two broad roofs plus central layers.
extra=int(sys.argv[1]) if len(sys.argv)>1 else 2
B=[]
def add(x,y,z):B.append({'x':x,'y':y,'z':z,'type':'stone'})
def ring(a,z=0):
 b=23-a
 for x in range(a,b+1):
  for y in range(a,b+1):
   if x in (a,b) or y in (a,b):add(x,y,z)
for a in (6,7,8):ring(a)
for x in range(8,16):
 for y in range(8,16):
  if not(11<=x<=12 and 11<=y<=12):add(x,y,1)
for z in (2,3):
 for x in range(8,16):
  for y in range(8,16):add(x,y,z)
for z in range(4,4+extra):
 for x in range(10,14):
  for y in range(10,14):add(x,y,z)
c=3*len(B);print(len(B),c,file=sys.stderr);assert c<=1000
json.dump({'blocks':B},open('fort.json','w'))
