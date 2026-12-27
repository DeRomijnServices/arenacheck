import json, numpy as np, math, sys
MAT={'wood':(1,.05,40,10000),'steel':(5,.1,200,80000),'cable':(1.5,.02,100,20000),'track':(0,.25,150,80000)}
class Bridge:
 def __init__(self,path='bridge.json'):
  d=json.load(open(path)); self.d=d
  self.names=['T0','T12','L1','R1','L2','R2','LB','RB']+[f'T{i}' for i in range(1,12)]+list(d['joints'])
  # unique/order irrelevant
  self.names=list(dict.fromkeys(self.names)); self.n=len(self.names); self.ix={s:i for i,s in enumerate(self.names)}
  self.xy={s:np.array(v,dtype=float) for s,v in d['joints'].items()}
  for i in range(13):self.xy[f'T{i}']=np.array([4*i,0.])
  self.xy.update({'L1':np.array([0.,-4]),'R1':np.array([48.,-4]),'L2':np.array([0.,-8]),'R2':np.array([48.,-8]),'LB':np.array([-12.,0.]),'RB':np.array([60.,0.])})
  self.beams=[(f'T{i}',f'T{i+1}','track') for i in range(12)]+[tuple(x) for x in d['beams']]
  self.fixed={'T0','T12','L1','R1','L2','R2','LB','RB'}
  self.free=np.array([i for i,s in enumerate(self.names) if s not in self.fixed]); self.fi={n:k for k,n in enumerate(self.free)}
  self.props=[]
  for a,b,m in self.beams:
   delta=self.xy[b]-self.xy[a]; L=np.linalg.norm(delta); self.props.append((L,delta/L))
 def calc(self, loads, alive, cables=None, getforces=False):
  # loads node force tonnes downward positive scalar
  ndof=2*len(self.free); K=np.zeros((ndof,ndof)); F=np.zeros(ndof)
  for n,wt in loads.items():
   if n not in self.fixed:
    k=self.fi[self.ix[n]]; F[2*k+1]-=wt
  for bi,(a,b,m) in enumerate(self.beams):
   if not alive[bi]:continue
   if cables is not None and m=='cable' and not cables.get(bi,True):continue
   L,e=self.props[bi]; EA=MAT[m][3]; ia=self.ix[a];ib=self.ix[b]
   dofs=[]
   for node in (ia,ib):
    if node in self.fi:
     k=self.fi[node];dofs.extend([2*k,2*k+1])
    else:dofs.extend([-1,-1])
   vec=np.array([-e[0],-e[1],e[0],e[1]])*math.sqrt(EA/L)
   inds=[q for q in dofs if q>=0]
   for ii,q in enumerate(dofs):
    if q<0:continue
    for jj,r in enumerate(dofs):
     if r>=0:K[q,r]+=vec[ii]*vec[jj]
  try:u=np.linalg.solve(K,F)
  except np.linalg.LinAlgError:u=np.linalg.lstsq(K,F,rcond=None)[0]
  maxdisp=np.max(np.abs(u)) if len(u) else 0
  forces=[]
  for bi,(a,b,m) in enumerate(self.beams):
   if not alive[bi]:forces.append(0.);continue
   L,e=self.props[bi];ia=self.ix[a];ib=self.ix[b];uv=[]
   for node in (ia,ib):
    if node in self.fi:
     k=self.fi[node];uv.extend(u[2*k:2*k+2])
    else:uv.extend([0.,0.])
   uv=np.array(uv); force=MAT[m][3]/L*np.dot(np.array([uv[2]-uv[0],uv[3]-uv[1]]),e)
   if cables is not None and m=='cable' and not cables.get(bi,True):force=0.
   forces.append(force)
  return maxdisp,np.array(forces),u
 def weights(self,alive):
  loads={s:0. for s in self.names}
  for bi,(a,b,m) in enumerate(self.beams):
   if alive[bi]:
    w=MAT[m][1]*self.props[bi][0]/2;loads[a]+=w;loads[b]+=w
  return loads
 def axle_loads(self,W,pos):
  # pos = front axle track joint index 0..21
  cars=[0,0,0,0]
  for q in range(W-20):cars[(3-q%4)]+=1
  weights=[12]+[2+cars[i] for i in range(4)]
  loads=self.weights(self.alive)
  for i in range(10):
   j=pos-i
   if 0<=j<=12:loads[f'T{j}']+=weights[i//2]/2
  return loads
 def check(self,W,pos,verbose=False):
  while True:
   loads=self.axle_loads(W,pos)
   active=np.ones(len(self.beams),bool)
   # iterate cables; calc treats false slack with zero instead of tiny stiffness
   cables={i:True for i,b in enumerate(self.beams) if b[2]=='cable' and self.alive[i]}
   for z in range(100):
    disp,forces,u=self.calc(loads,self.alive,cables)
    new={i:(forces[i]>=-1e-7) for i in cables}
    if new==cables:break
    cables=new
   else:print('cable iter fail')
   # use tiny stiffness to avoid loose mechanisms exact zero; recompute full active incl slack tiny not implemented
   if disp>1.00001:return False,('collapse',pos,disp)
   ratios=[]
   for i,(a,b,m) in enumerate(self.beams):
    if not self.alive[i]:continue
    if m=='cable':
     if not cables.get(i,True):continue
     lim=100
    elif m=='track':lim=150
    else:
     lim=MAT[m][2]
     if forces[i]<0:lim=min(lim,(1000 if m=='wood' else 6000)/self.props[i][0]**2)
    ratio=(forces[i] if forces[i]>0 else -forces[i])/lim
    ratios.append((ratio,i))
   if not ratios:return False,('nobeams',pos)
   ratio,i=max(ratios,key=lambda z:(z[0],-z[1]))
   if ratio<=1.00001:return True,None
   self.alive[i]=False
   if verbose:print('break',W,pos,i,self.beams[i],forces[i],ratio)
   if self.beams[i][2]=='track':return False,('track',pos,i)
 def run(self,maxw=300,verbose=False,start=20):
  self.alive=np.ones(len(self.beams),bool)
  last=0
  for W in range(start,maxw+1):
   ok=True
   for pos in range(22):
    good,why=self.check(W,pos,verbose)
    if not good:
     if verbose:print('FAIL',W,why)
     return last
   last=W
  return last
if __name__=='__main__':
 b=Bridge(sys.argv[1] if len(sys.argv)>1 else 'bridge.json');print('cost',sum(MAT[m][0]*b.props[i+12][0] for i,(a,c,m) in enumerate(b.d['beams'])))
 print('score',b.run(verbose=True,maxw=int(sys.argv[2]) if len(sys.argv)>2 else 200))
