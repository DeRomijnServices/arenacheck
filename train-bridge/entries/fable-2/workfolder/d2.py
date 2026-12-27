from des import *
import sys
def arch2(h,mode,hang='cable'):
    joints={};mem=[]
    for i in range(1,12):
        x=4.0*i;joints['A%d'%i]=[x,round(h*(1-((x-24)/24)**2),1)]
    ch=['T0']+['A%d'%i for i in range(1,12)]+['T12']
    for a,b in zip(ch,ch[1:]):mem.append((a,b,'strut'))
    for i in range(1,12):
        mem.append(('A%d'%i,'T%d'%i,hang))
        if mode==0:
            if i<6:mem.append(('A%d'%i,'T%d'%(i+1),'strut'))
            if i>6:mem.append(('A%d'%i,'T%d'%(i-1),'strut'))
        elif mode==1:
            if i<=6 and i>1:mem.append(('A%d'%i,'T%d'%(i-1),'strut'))
            if i>=6 and i<11:mem.append(('A%d'%i,'T%d'%(i+1),'strut'))
        else:
            if i<11:mem.append(('A%d'%i,'T%d'%(i+1),'strut'))
            if i>1:mem.append(('A%d'%i,'T%d'%(i-1),'strut'))
    return joints,mem
if __name__!="__main__":
  sys.exit(0) if False else None
bestr=None
for h in (6,9,12,16):
    for mode in (0,1,2):
        for hang in ('cable','strut'):
            j,m=arch2(h,mode,hang)
            r=best(j,m,lo=20,hi=900)
            print(h,mode,hang,r and (r[0],len(r[2]),round(r[3],1),round(r[4],3),round(r[5],3)),flush=True)
            if r and (bestr is None or r[0]>bestr[0]):
                bestr=r;save(j,r[2]);print('saved')
