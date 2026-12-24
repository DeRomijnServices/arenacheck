import sys
a,b,s,o=sys.argv[1:];a=int(a);b=int(b)
def ex(x,y,z,n):
  P=[(x,y),(23-x,23-y),(23-y,x),(y,23-x),(y,x),(23-y,23-x),(23-x,y),(x,23-y)];r=[]
  for p in P[:n]:
    if (*p,z) not in r:r.append((*p,z))
  return r
done=set()
with open(o,'w') as f:
  for l in open(s):
    x,y,z,t=map(int,l.split())
    for c in ex(x,y,z,a):
      if c in done:continue
      done.update(ex(*c,b));print(*c,t,file=f)
