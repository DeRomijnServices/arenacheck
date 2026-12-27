s=open('s.c').read()
def r(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a)); s=s.replace(a,b)
r("static double F[160];","static double THR=1e18,E0=0,KV=1,KC=1;")
r("static double KV=1,KC=1;\n","")
r("  memcpy(pend,q,sizeof(int)*nq);np=nq;}","  memcpy(pend,q,sizeof(int)*nq);np=nq;}")
r("  for(int z=0;z<np;z++){int c=pend[z];","  for(int z=0;z<np;z++){int c=pend[z];\n   if(THR<1e17&&z%4==3){double S=E0;for(int k=0;k<e->m;k++)if(um[k]>1)S+=KV*((k<12?20:e->L[k]*PR[e->t[k]]*e->n[k])+2)*(um[k]-1);if(S>THR)return -2;}\n")
r(" double um[160];if(!factor(e,0,1e-8))return 1e9;\n double md=evalc(e,d->W,0,22,nm_,um);if(md<0)return 1e9;\n double E=",
" double um[160];double E=")
r("if(md>1){ok=0;","if(E>thr)return 1e9;if(!factor(e,0,1e-8))return 1e9;THR=thr;E0=E;double md=evalc(e,d->W,0,22,nm_,um);THR=1e18;if(md<0)return 1e9;\n if(md>1){ok=0;")
r("X*e,int*feas){","X*e,int*feas,double thr){")
r("energy(&cur,&e,&fe)","energy(&cur,&e,&fe,1e18)")
r("double En=energy(&n,&e,&fe);","double th=E-T*log(U()+1e-300);double En=energy(&n,&e,&fe,th);")
r("if(En<E||U()<exp((E-En)/T))","if(En<=th)")
open('s.c','w').write(s)
