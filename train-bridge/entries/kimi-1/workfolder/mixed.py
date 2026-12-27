import json,math,numpy as np,sys
from sim import Bridge,MAT
from optimize import warren

def get_demand(d,groups,W,ns=None):
 json.dump(d,open('.mix.json','w'));b=Bridge('.mix.json');b.alive=np.ones(len(b.beams),bool)
 posmax=np.full(len(b.beams),-1e99);negmax=np.full(len(b.beams),-1e99)
 # actual maximum tensile and compressive magnitudes
 tens=np.zeros(len(b.beams));comp=np.zeros(len(b.beams));minf=np.full(len(b.beams),1e99);maxf=np.full(len(b.beams),-1e99)
 for pos in range(22):
  loads=b.axle_loads(W,pos);cables={i:True for i,x in enumerate(b.beams) if x[2]=='cable'}
  for z in range(20):
   disp,f,u=b.calc(loads,b.alive,cables)
   new={i:(f[i]>=-1e-7) for i in cables}
   if new==cables:break
   cables=new
  tens=np.maximum(tens,f);comp=np.maximum(comp,-f);minf=np.minimum(minf,f);maxf=np.maximum(maxf,f)
 # group totals if parallel
 if ns is not None:
  for i,n in enumerate(ns):
   tens[i+12]*=n;comp[i+12]*=n;minf[i+12]*=n;maxf[i+12]*=n
 return b,tens,comp,minf,maxf

def allocate(h,W,iterations=2,allowed=('wood','steel','cable')):
 d,groups=warren(h);ns=None
 for iteration in range(iterations):
  if ns is not None:
   d['beams']=[]
   for g,n,mat in zip(groups,ns,mats):d['beams'] += [[g[0],g[1],mat]]*n
  b,t,c,mn,mx=get_demand(d,groups,W,ns)
  ns=[];mats=[];cost=0
  for i,g in enumerate(groups):
   L=b.props[i+12][0];tt=t[i+12];cc=c[i+12]
   options=[]
   if 'wood' in allowed:
    n=max(1,math.ceil((tt/40-1e-8)),math.ceil((cc/min(40,1000/L**2)-1e-8)))
    options.append((n*L,n,'wood'))
   if 'steel' in allowed:
    n=max(1,math.ceil((tt/200-1e-8)),math.ceil((cc/min(200,6000/L**2)-1e-8)))
    options.append((n*5*L,n,'steel'))
   if 'cable' in allowed and cc<1e-6:
    n=max(1,math.ceil((tt/100-1e-8)))
    options.append((n*1.5*L,n,'cable'))
   co,n,mat=min(options)
   cost+=co;ns.append(n);mats.append(mat)
 out={'joints':d['joints'],'beams':[]}
 for g,n,mat in zip(groups,ns,mats):out['beams'] += [[g[0],g[1],mat]]*n
 return out,cost,len(out['beams']),ns,mats
if __name__=='__main__':
 for h in [3,4,5,6,7,8,9,10,12]:
  for W in [150,200,250,300,400,500]:
   d,c,n,ns,mats=allocate(h,W)
   print(h,W,round(c,1),n,'scoreest',end=' ')
   if c<=800 and n<=150:
    json.dump(d,open('.cand.json','w'));print(Bridge('.cand.json').run(maxw=W+2),flush=True)
   else:print('-',flush=True)
