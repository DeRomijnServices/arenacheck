from des import *
exec(open('d2.py').read().split('bestr=None')[0].replace('if __name__!="__main__":','').replace('  sys.exit(0) if False else None',''))
import des
def best1(j,m,lo,hi):
    res=None
    while hi-lo>1:
        W=(lo+hi)//2
        cnt,beams,co,r,d=size(j,m,W,margin=1.01)
        if co<=800 and len(beams)<=150 and r<=1.0: lo=W;res=(W,beams,co)
        else: hi=W
    return res
br=None
for h in (6,7):
    j,m=arch2(h,2,'strut');r=best1(j,m,270,310)
    print(h,r and (r[0],r[2]),flush=True)
    if r and (br is None or r[0]>br[0]):br=r;save(j,r[1],'cand.json')
