from sim import *
import sys
def build(f,ns,dm,hm):
    J={};M=[]
    for i in range(1,12):
        x=4*i;y=round(f*(1-((x-24)/24)**2),1);J['A%d'%i]=[x,y]
    ch=['T0']+['A%d'%i for i in range(1,12)]+['T12']
    for a,b in zip(ch,ch[1:]):M.append([a,b,'steel',ns])
    for i in range(1,12):M.append(['A%d'%i,'T%d'%i,hm,1])
    for i in range(1,12):
        if i<=6 and i>1:M.append(['A%d'%i,'T%d'%(i-1),dm,1])
        if i>=6 and i<11:M.append(['A%d'%i,'T%d'%(i+1),dm,1])
    return J,M
