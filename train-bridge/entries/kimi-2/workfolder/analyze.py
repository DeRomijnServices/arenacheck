import eval as e,numpy as np
W=int(__import__('sys').argv[1]) if len(__import__('sys').argv)>1 else 213
fs=[]
for p in range(22):
 load=e.base_load.copy();ax=e.train(W)
 for j,w in enumerate(ax):
  q=p-j
  if 0<=q<=12:load[2*e.ix[f'T{q}']+1]-=w
 u,f=e.solve(load,set());fs.append(f)
a=np.array(fs);r=np.max(abs(a)/e.limits,axis=0)
for i,m in enumerate(e.members):print(i,m,'maxf',round(max(abs(a[:,i])),1),'ratio',round(r[i],3))
