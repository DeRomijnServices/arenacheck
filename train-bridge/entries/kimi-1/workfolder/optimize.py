import json,math,numpy as np,sys
from sim import Bridge,MAT

def warren(h=4,spacing=4):
 # nodes at spacing, only if exactly grid
 joints={f'b{i}':[spacing*i,-h] for i in range(1,48//spacing)}
 beams=[];groups=[]
 for i in range(1,47//spacing):
  groups.append((f'b{i}',f'b{i+1}','wood'))
 groups.append(('T0','b1','wood'))
 for i in range(1,12):
  groups.append((f'T{i}',f'b{i}','wood'))
  if i<11:groups.append((f'T{i}',f'b{i+1}','wood'))
 groups.append(('T12','b11','wood'))
 return {'joints':joints,'beams':[list(x) for x in groups]},groups

def demands(d,groups,W):
 json.dump(d,open('.opt.json','w'));b=Bridge('.opt.json');b.alive=np.ones(len(b.beams),bool)
 env=np.zeros(len(b.beams));sgn=np.zeros(len(b.beams))
 for pos in range(22):
  loads=b.axle_loads(W,pos);cables={};disp,f,u=b.calc(loads,b.alive,cables)
  env=np.maximum(env,np.abs(f));sgn+=np.sign(f)
 return b,env

def allocate(h,W):
 d,groups=warren(h);b,env=demands(d,groups,W)
 ns=[]
 for i,g in enumerate(groups):
  force=env[i+12];lim=40 if h<=5 else min(40,1000/(h*h+16))
  # actual length by group
  L=b.props[i+12][0];lim=40 if force==0 else min(40,1000/L**2)
  ns.append(max(1,math.ceil(force/lim*.999999)))
 out={'joints':d['joints'],'beams':[]}
 for g,n in zip(groups,ns):out['beams'] += [list(g)]*n
 cost=sum(b.props[i+12][0]*n for i,n in enumerate(ns))
 return out,cost,len(out['beams']),ns,env[12:]
if __name__=='__main__':
 for h in [2,3,4,5,6,7,8,10,12]:
  for W in [60,80,100,120,150,200]:
   d,c,n,ns,e=allocate(h,W)
   print(h,W,round(c,1),n,'scoreest',end=' ')
   if c<=800 and n<=150:
    json.dump(d,open('.cand.json','w'));print(Bridge('.cand.json').run(maxw=W+2),flush=True)
   else:print('-',flush=True)
