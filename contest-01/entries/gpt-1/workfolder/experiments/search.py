from opt import *
import collections,math
orbits=collections.defaultdict(list)
for k,(z,j,i) in enumerate(cells):
 if (z==0 and 1<=j<=5 or z==1 and 1<=j<=2 or z>=2 and j<=2):
  orbits[z,j,i].append(k)
keys=list(orbits)
def unpack(a):return {r:int(a[ks[0]]) for r,ks in orbits.items()}
def pack(d):
 a=bytearray(b'0'*5760)
 for r,t in d.items():
  for k in orbits[r]:a[k]=t+48
 return a.decode()
def show(d):return ' '.join('/'.join(''.join('-wsi'[d[z,j,i]] for i in range(j+1)) for j in range(1 if z<2 else 0,6 if z==0 else 3)) for z in range(10))
def init():
 d=unpack(encode(['-iss','-s','ss','ss','ss','ss','s','s']))
 for z,j,i in d:
  if z==0 and i==j:d[z,j,i]=0
 return d
def valid(d):
 dist={}
 for r,t in d.items():
  if not t:continue
  z,j,i=r
  dist[r]=0 if not z or j==0 and z==2 else dist.get((z-1,j,i),3)
  for a,b in [(j-1,i),(j,i-1)]:
   if b>=0:dist[r]=min(dist[r],1+dist.get((z,max(a,b),min(a,b)),3))
  if dist[r]>2:return False
 return True
def mut(d):
 while True:
  e=d.copy()
  for _ in range(random.choice([1,1,1,2,2,3,4])):
   z,j,i=r=random.choice(keys)
   t=e[r]
   v=random.choice([0,1,2,2,3] if t else [1,2,2])
   e[r]=v
   if random.random()<.25:
    for k in range(j+1):e[z,j,k]=v
  if e!=d and valid(e):return e
if __name__=='__main__':
 keep=[]
 for run in range(10):
  d=init() if run<2 else random.choice(keep[:5])[2]
  f=test(pack(d),200)
  for it in range(1300):
   e=mut(d)
   h=test(pack(e),200)
   if h>=f or random.random()<math.exp((h-f)/(.09*(1-it/1300)**2+.006)):
    f,d=h,e
    if it%10==0 or it>1100:
     if all(d!=row[2] for row in keep) and (len(keep)<20 or f>keep[-1][0]):
      keep.append((f,show(d),d))
      keep=sorted(keep,reverse=True)[:20]
  res=sorted([(test(pack(d)),s,d) for _,s,d in keep],reverse=True)
  for f,s,d in res[:3]:print(run,f,cost(pack(d)),s,flush=True)
  open('best'+str(run),'w').write(pack(res[0][2]))
