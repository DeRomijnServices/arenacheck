from des import *
j,m=arch(h=16,diag=1)
for W in (100,300):
    cnt,beams,co,r,d=size(j,m,W)
    print(W,len(beams),co,r,d)
    mT,mC,ratio,maxd,L=analyze(j,beams,W)
    for i in np.argsort(-ratio)[:6]:
        print(i, (['track']*12+beams)[i] if i>=12 else 'track',mT[i],mC[i],ratio[i],L[i])
