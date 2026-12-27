import json,math,numpy as np,sys
D=json.load(open('bridge.json')); J=D['joints']; B=[tuple(x) for x in D['beams']]
P={**{f'T{i}':[4*i,0] for i in range(13)},**J}
names=list(P); ix={n:i for i,n in enumerate(names)}
EA={'wood':10000,'steel':80000,'cable':20000,'track':80000}; wt={'wood':.05,'steel':.1,'cable':.02,'track':.25}
members=[(f'T{i}',f'T{i+1}','track') for i in range(12)]+B
lengths=np.array([math.dist(P[a],P[b]) for a,b,m in members])
fixed={ix['T0'],ix['T12']}; N=len(P); free=np.array([i for i in range(2*N) if i//2 not in fixed])
limits=np.array([150 if m=='track' else 200 if m=='steel' else 100 if m=='cable' else 40 for a,b,m in members],float)
for i,(a,b,m) in enumerate(members):
 if m in ('wood','steel'): limits[i]=min(limits[i],(1000 if m=='wood' else 6000)/lengths[i]**2)
base_load=np.zeros(2*N)
for (a,b,m),l in zip(members,lengths):
 w=wt[m]*l;base_load[2*ix[a]+1]-=w/2;base_load[2*ix[b]+1]-=w/2

def train(W):
 cars=[2.]*4
 for j in range(W-20):cars[(3-j)%4]+=1
 return [6.,6.]+sum([[c/2,c/2] for c in cars],[])

def solve(load,broken):
 active=np.array([m!='cable' for a,b,m in members])
 for it in range(100):
  K=np.zeros((2*N,2*N))
  for z,(a,b,m) in enumerate(members):
   if z in broken:continue
   pa,pb=np.array(P[a]),np.array(P[b]);d=pb-pa;l=lengths[z];c=d/l;fac=(1 if active[z] else 1e-8)
   k=EA[m]/l*fac;q=np.r_[-c,c];ii=np.array([2*ix[a],2*ix[a]+1,2*ix[b],2*ix[b]+1]);K[np.ix_(ii,ii)]+=k*np.outer(q,q)
  u=np.zeros(2*N)
  try:u[free]=np.linalg.solve(K[np.ix_(free,free)],load[free])
  except:u[free]=np.linalg.lstsq(K[np.ix_(free,free)],load[free],rcond=None)[0]
  fs=np.zeros(len(members))
  for z,(a,b,m) in enumerate(members):
   if z in broken:continue
   pa,pb=np.array(P[a]),np.array(P[b]);d=pb-pa;l=lengths[z];c=d/l;fac=(1 if active[z] else 1e-8)
   q=np.r_[-c,c];ii=np.array([2*ix[a],2*ix[a]+1,2*ix[b],2*ix[b]+1]);fs[z]=EA[z]*0 if False else EA[m]/l*fac*q@u[ii]
  change=False
  for z,(a,b,m) in enumerate(members):
   if m=='cable' and z not in broken:
    if active[z] and fs[z]<-1e-7:active[z]=False;change=True
    if not active[z] and fs[z]>1e-7:active[z]=True;change=True
  if not change:break
 return u,fs

def state(W,p,broken=set(),verbose=False):
 load=base_load.copy(); ax=train(W)
 for j,w in enumerate(ax):
  q=p-j
  if 0<=q<=12:load[2*ix[f'T{q}']+1]-=w
 broken=set(broken)
 while True:
  u,f=solve(load,broken)
  md=np.max(np.abs(u))
  if md>1.00001:return False,md,f,broken,'disp'
  ratios=np.array([abs(f[i])/limits[i] if i not in broken else 0 for i in range(len(members))])
  z=int(np.argmax(ratios))
  if ratios[z]>1.00001:
   if z<12:return False,md,f,broken,'track'
   broken.add(z)
   # remove weight
   a,b,m=members[z];w=wt[m]*lengths[z];load[2*ix[a]+1]+=w/2;load[2*ix[b]+1]+=w/2
   continue
  return True,md,f,broken,'ok'

def run(maxw=300,verbose=False):
 broken=set()
 for W in range(20,maxw+1):
  for p in range(22):
   ok,md,f,broken,why=state(W,p,broken)
   if not ok:
    if verbose:print('FAIL',W,p,md,why,'broken',sorted(broken));show(W,p,f)
    return W-1
 return maxw

def show(W,p,f=None):
 if f is None:f=state(W,p)[2]
 r=np.abs(f)/limits
 for z in np.argsort(r)[-20:][::-1]:print(z,members[z],round(f[z],2),'lim',round(limits[z],2),'ratio',round(r[z],3))
if __name__=='__main__':
 if len(sys.argv)>1:
  W=int(sys.argv[1]);p=int(sys.argv[2]) if len(sys.argv)>2 else 11;ok,md,f,br,why=state(W,p);print(ok,md,why);show(W,p,f)
 else:print('score',run(300,True))
