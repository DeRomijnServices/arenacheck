import json,sys
# central.py rings roof_radius roof_layers side_shell(0/1)
nr=int(sys.argv[1]); r=int(sys.argv[2]); layers=int(sys.argv[3]); shell=int(sys.argv[4]) if len(sys.argv)>4 else 0
B=[]
def add(x,y,z,t='stone'):
 assert not(z==0 and 9<=x<=14 and 9<=y<=14)
 assert not(11<=x<=12 and 11<=y<=12 and z<2)
 B.append(dict(x=x,y=y,z=z,type=t))
def ring(a,z=0):
 b=23-a
 for x in range(a,b+1):
  for y in range(a,b+1):
   if x==a or x==b or y==a or y==b:add(x,y,z)
for i in reversed(range(nr)):ring(8-i)
if shell:
 # Ground-supported z=1 bridges to a close-fitting shell around the core.
 for y in range(10,14):
  for x in (8,9,10,13,14,15):add(x,y,1)
 for x in (11,12):
  for y in (8,9,10,13,14,15):add(x,y,1)
for z in range(2,2+layers):
 for x in range(12-r,12+r):
  for y in range(12-r,12+r):add(x,y,z)
c=sum(3 if b['type']=='stone' else 14 for b in B)
print(len(B),c,file=sys.stderr);assert c<=1000
json.dump({'blocks':B},open('fort.json','w'))
