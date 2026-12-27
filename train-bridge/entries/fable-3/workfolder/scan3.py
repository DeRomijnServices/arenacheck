from gen import *
import time
t0=time.time(); best=180
for W,H in ((200,10),(215,10),(200,12),(215,12),(230,12)):
        if time.time()-t0>30: break
        r=design(14,H,W,0,2,iters=4)
        j,be,b=r; rr=ratio(b,W)[0]
        print(H,W,round(b.cost),len(be),round(rr,2),flush=True)
        if b.cost<=800 and len(be)<=150 and rr<=1 and W>best:
            best=W; json.dump({'joints':j,'beams':be},open('bridge.json','w')); print('saved',flush=True)
