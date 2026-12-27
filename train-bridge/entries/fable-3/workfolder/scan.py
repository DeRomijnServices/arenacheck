from gen import *
import itertools,time
t0=time.time(); best=None
for y0,H,n,nh in itertools.product((-8,0,-4),(16,12,8),(14,12,10),(2,3)):
    for W in (120,200,280):
        if time.time()-t0>75: break
        try: r=design(n,H,W,y0,nh,iters=4)
        except Exception as e: print('err',e); continue
        if r is None: continue
        j,be,b=r; rr=ratio(b,W)[0]
        print(y0,H,n,nh,W,round(b.cost),len(be),round(rr,2),flush=True)
        if b.cost<=800 and len(be)<=150 and rr<=1 and (best is None or W>best):
            best=W; json.dump({'joints':j,'beams':be},open('bridge.json','w')); print('saved',flush=True)
