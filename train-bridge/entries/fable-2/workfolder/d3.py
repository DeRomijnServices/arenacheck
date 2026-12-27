from des import *
exec(open('d2.py').read().split('bestr=None')[0].replace('if __name__!="__main__":','').replace('  sys.exit(0) if False else None',''))
br=None
for h in (4,5,7,8):
    for mode,hang in ((2,'strut'),(0,'strut'),(2,'cable')):
        j,m=arch2(h,mode,hang)
        r=best(j,m,lo=200,hi=600)
        print(h,mode,hang,r and (r[0],len(r[2]),round(r[3],1),round(r[4],3)),flush=True)
        if r and r[0]>277 and (br is None or r[0]>br[0]):
            br=r;save(j,r[2],'cand.json');print('cand')
