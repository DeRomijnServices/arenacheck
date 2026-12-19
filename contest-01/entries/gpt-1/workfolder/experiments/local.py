from small import *
def near(d):
 for r,t in d.items():
  z,j,i=r
  if z>7 or (z>0 and i+j>3) or (z==0 and i+j>6):continue
  for v in range(4):
   if v==t:continue
   e=d.copy();e[r]=v
   if valid(e):yield e
def climb(d,k):
 seen=set()
 for it in range(12):
  r=[]
  for e in [d,*near(d)]:
   a=pack(e)
   if a in seen:continue
   seen.add(a)
   r.append((test(a,300),show(e),e))
  cand=sorted(r,reverse=True)[:6]
  f,s,e=max((test(pack(e)),s,e) for _,s,e in cand+[(0,show(d),d)])
  print(k,it,f,cost(pack(e)),s,flush=True)
  if e==d:break
  d=e
 open('local'+str(k),'w').write(pack(d))
if __name__=='__main__':
 for k,(g,l) in enumerate([('issss',[3,3,3,2,1]),('issss',[3,3,3,3,1]),('isssw',[3,3,3,2,1]),('isss',[3,3,3,2,1]),('iis',[3,3,3,2,1])]):
  climb(unpack(shape(g,l)),k)
