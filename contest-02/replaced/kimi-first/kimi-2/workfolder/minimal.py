import json,sys
# Three ground rings; 8x8 roofs on six support pillars and the core.
layers=int(sys.argv[1]) if len(sys.argv)>1 else 3
extra=int(sys.argv[2]) if len(sys.argv)>2 else 0
B=[]
def add(x,y,z):B.append({'x':x,'y':y,'z':z,'type':'stone'})
def ring(a,z=0):
 b=23-a
 for x in range(a,b+1):
  for y in range(a,b+1):
   if x in (a,b) or y in (a,b):add(x,y,z)
for a in (6,7,8):ring(a)
for x,y in [(8,9),(8,13),(11,8),(11,15),(15,9),(15,14)]:add(x,y,1)
for z in range(2,2+layers):
 for x in range(8,16):
  for y in range(8,16):add(x,y,z)
if extra:
 z=2+layers
 for x in range(10,14):
  for y in range(10,14):add(x,y,z)
c=3*len(B);print(len(B),c,file=sys.stderr);assert c<=1000
json.dump({'blocks':B},open('fort.json','w'))
