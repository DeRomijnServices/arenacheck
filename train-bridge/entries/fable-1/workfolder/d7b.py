from sim import *
import sys,itertools
def build(f,d1,d2,sh=2.0,y0=-8):
    J={};M=[]
    for i in range(1,12):
        x=4*i;y=round(y0+f*(1-abs((x-24)/24)**sh),1)
        if abs(y)<0.5: return None
        J['A%d'%i]=[x,y]
    ch=['L2' if y0==-8 else 'L1']+['A%d'%i for i in range(1,12)]+['R2' if y0==-8 else 'R1']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',1])
    for i in range(1,12):
        y=J['A%d'%i][1]
        M.append(['A%d'%i,'T%d'%i,'cable' if y>0 else ('wood' if y>=-5 else 'steel'),1])
    for i in range(1,12):
        lo,hi=(d1,d2) if i<=6 else (d2,d1)
        y=J['A%d'%i][1]
        if y<0: lo=hi='wood'
        M.append(['A%d'%i,'T%d'%(i-1),lo if i!=6 else d1,1])
        M.append(['A%d'%i,'T%d'%(i+1),hi if i!=6 else d1,1])
    return J,M
