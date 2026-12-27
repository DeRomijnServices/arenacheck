import json,math,numpy as np
D=json.load(open('bridge.json')); J=D['joints']; B=D['beams']
P={**{f'T{i}':[4*i,0] for i in range(13)},'L1':[0,-4],'L2':[0,-8],'R1':[48,-4],'R2':[48,-8],'LB':[-12,0],'RB':[60,0],**J}
names=list(P); ix={n:i for i,n in enumerate(names)}
EA={'wood':10000,'steel':80000,'cable':20000,'track':80000}; wt={'wood':.05,'steel':.1,'cable':.02,'track':.25}
members=[(f'T{i}',f'T{i+1}','track') for i in range(12)]+[tuple(x) for x in B]
fixed={ix['T0'],ix['T12']}
loads=np.zeros(2*len(P))
for a,b,m in members:
 l=math.dist(P[a],P[b]); w=wt[m]*l
 loads[2*ix[a]+1]-=w/2; loads[2*ix[b]+1]-=w/2
# loco at T0: axles 0,4, each 6t
loads[2*ix['T0']+1]-=12

def solve(verbose=False):
 active=[m!='cable' for a,b,m in members]
 for it in range(100):
  K=np.zeros((2*len(P),2*len(P)))
  for z,(a,b,m) in enumerate(members):
   fac=1 if active[z] else 1e-8
   pa,pb=np.array(P[a]),np.array(P[b]); d=pb-pa; l=np.linalg.norm(d); c=d/l; k=EA[m]/l*fac
   q=np.r_[-c,c]; ii=np.array([2*ix[a],2*ix[a]+1,2*ix[b],2*ix[b]+1]); K[np.ix_(ii,ii)]+=k*np.outer(q,q)
  free=np.array([i for i in range(2*len(P)) if i//2 not in fixed])
  u=np.zeros(2*len(P)); u[free]=np.linalg.lstsq(K[np.ix_(free,free)],loads[free],rcond=None)[0]
  fs=[]
  for z,(a,b,m) in enumerate(members):
   pa,pb=np.array(P[a]),np.array(P[b]); d=pb-pa; l=np.linalg.norm(d); c=d/l
   q=np.r_[-c,c]; ii=np.array([2*ix[a],2*ix[a]+1,2*ix[b],2*ix[b]+1]); f=EA[m]/l*(1 if active[z] else 1e-8)*q@u[ii]
   fs.append(f)
  change=False
  for z,(a,b,m) in enumerate(members):
   if m=='cable':
    if active[z] and fs[z]<-1e-7: active[z]=False;change=True
    if not active[z] and fs[z]>1e-7: active[z]=True;change=True
  if not change:break
 if verbose:
  print('iterations',it,'maxdisp',max(abs(u)))
  for i,n in enumerate(names):
   if max(abs(u[2*i:2*i+2]))>.1:print(n,u[2*i:2*i+2])
  for z,(a,b,m) in enumerate(members):
   if m=='cable' or abs(fs[z])>20:print(z,a,b,m,'f',fs[z],'active',active[z])
 return u,fs
if __name__=='__main__':solve(True)
