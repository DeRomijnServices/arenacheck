import random as r
from math import floor,sqrt
import json
from collections import Counter
r.seed(11)
def shot(kind):
 x,y=r.choice([0,24]),r.uniform(.5,23.5)
 if r.random()<.5:x,y=y,x
 def aim():return r.uniform(11.1,12.9) if kind==2 else r.gauss(12,2.4 if kind else 1.6)
 dx,dy=aim()-x,aim()-y
 h=r.uniform(3,9)
 a=4*h-3
 b=a+.5
 stop=1 if kind==2 else (b+sqrt(b*b+2*a))/(2*a)
 times=[0,stop]
 for p,d in [(x,dx),(y,dy)]:
  for i in range(1,24):
   t=(i-p)/d
   if 0<t<stop: times.append(t)
 if kind!=2:
  for i in range(1,10):
   v=b*b-4*a*(i-.5)
   if v<0:break
   times.extend([(b+sqrt(v))/(2*a),(b-sqrt(v))/(2*a)])
 times.sort()
 for l,u in zip(times,times[1:]):
  t=(l+u)*.5
  yield floor(x+dx*t),floor(y+dy*t),0 if kind==2 else floor(.5+t*(b-a*t))
def adj(p):
 x,y,z=p
 yield x+1,y,z
 yield x-1,y,z
 yield x,y+1,z
 yield x,y-1,z
core={(x,y,z) for x in [11,12] for y in [11,12] for z in [0,1]}
orig={(i['x'],i['y'],i['z']):dict(wood=30,stone=80,iron=240)[i['type']] for i in json.load(open('fort.json'))['blocks']}
cost={30:1,80:3,240:14}
def below(p):return (p[0],p[1],p[2]-1)
def supported(p,n=2):
 if p[2]==0 or below(p) in core:return True
 if below(p) in blocks and supported(below(p),n):return True
 return n>0 and any(q in blocks and supported(q,n-1) for q in adj(p))
def collapse(p):
 x,y,z=p
 # only potential dependents of lost block
 for i in range(max(z,1),5):
  for j in range(-2,3):
   for k in range(abs(j)-2,3-abs(j)):
    q=x+j,y+k,i
    if q in blocks and not supported(q): del blocks[q]
def test():
 global blocks
 blocks=orig.copy()
 cash=1000-sum(cost[h] for h in orig.values())
 health=100
 for w in range(1,41):
  kinds=[0]*(4+w)+[1]*(w if w%2==0 else 0)
  r.shuffle(kinds)
  if w%3==0:kinds.extend([2,2])
  for kind in kinds:
   dmg=200+20*w if kind==2 else 60+6*w
   for p in shot(kind):
    if p in core:
     if kind!=1:health-=dmg
     if health<=0:return w-1,kind
     break
    if p not in blocks:continue
    if kind==1:
     if orig[p]==30:
      queue=[p]
      for q in queue:
       for a in list(adj(q))+[below(q),(q[0],q[1],q[2]+1)]:
        if len(queue)<8 and a in blocks and orig[a]==30 and a not in queue:queue.append(a)
      for q in queue:del blocks[q]
      for q in queue:collapse(q)
     break
    t=blocks[p]
    blocks[p]-=dmg
    dmg-=t
    if blocks[p]<=0:
     del blocks[p]
     collapse(p)
    if dmg<=0:break
  for p,t in orig.items():
   if p not in blocks and cost[t]<=cash and (not p[2] or below(p) in blocks or below(p) in core):
    blocks[p]=t
    cash-=cost[t]
 return 40,0
a=[test() for _ in range(400)]
print(Counter(a),sum(i for i,j in a)/len(a))
