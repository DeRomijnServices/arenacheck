s=open('w/s.cpp').read()
def r(a,b):
    global s
    assert a in s,a
    s=s.replace(a,b)
r("Sim&w,int*cause=0){Sim I;","Sim&w,int*cause=0,double*ref=0,double*out=0){Sim I;")
r("if(i-lo==59&&s/60<cut-0.7)return s/60;if(i-lo==199&&s/200<cut-0.35)return s/200;}","int q=i-lo+1;int x=q==40?0:q==120?1:q==300?2:-1;if(x>=0){static const double M[3]={.3,.15,.07};if(out)out[x]=s/q;if(ref&&s/q-ref[x]<cut-M[x])return -1;}}")
r("double e=eval(b,cost,0,N,-9,w),be=e;","double ref[3]={0},out[3]={0};double e=eval(b,cost,0,N,-9,w,0,0,ref),be=e;")
r("eval(b,cost,0,N,lim,w)","eval(b,cost,0,N,lim-e,w,0,ref,out)")
r("cur=d;e=f;","cur=d;e=f;memcpy(ref,out,sizeof ref);")
open('w/s.cpp','w').write(s)
