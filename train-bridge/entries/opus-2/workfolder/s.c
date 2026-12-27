#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define NN 59
#define MM 150
typedef unsigned __int128 u128;
typedef struct{int a,b,t,n;}Mem;
typedef struct{int sym;double x[NN],y[NN];char on[NN],cen[NN];int m;Mem g[MM];int W;}D;
static const double PR[3]={1,5,1.5},WT[3]={.05,.1,.02},EA[3]={1e4,8e4,2e4};
static unsigned long long rs=1;
static double U(){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return (rs>>11)*(1.0/9007199254740992.0);}
static int R(int n){return (int)(U()*n);}
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static int mir(const D*d,int i){if(!d->sym)return i;if(i<13)return 12-i;if(i<19)return ((i-13)^1)+13;if(d->cen[i])return i;return ((i-19)^1)+19;}
static double lim(int t,double L,int push){
 if(t==3)return 150; if(t==2)return push?0:100;
 if(t==0)return push?fmin(40,1000/(L*L)):40; return push?fmin(200,6000/(L*L)):200;}
// expanded
typedef struct{int m;int a[MM*2+12],b[MM*2+12],t[MM*2+12],n[MM*2+12],g[MM*2+12];double L[MM*2+12],c[MM*2+12],s[MM*2+12];
 double cost;int nb;int dof[NN];int nd;double x[NN],y[NN];int fst[104];}X;
static int badbeam(double x1,double y1,double x2,double y2){
 double e=1e-9;if(x1>x2){double q=x1;x1=x2;x2=q;q=y1;y1=y2;y2=q;}
 if(x1<0&&x2>0){double y=y1+(y2-y1)*(0-x1)/(x2-x1);if(y<-e)return 1;}
 if(x1<48&&x2>48){double y=y1+(y2-y1)*(48-x1)/(x2-x1);if(y<-e)return 1;}
 return 0;}
static int expand(const D*d,X*e){
 memcpy(e->x,d->x,sizeof d->x);memcpy(e->y,d->y,sizeof d->y);
 char used[NN]={0};e->m=0;e->cost=0;e->nb=0;
 for(int i=0;i<12;i++){int k=e->m++;e->a[k]=i;e->b[k]=i+1;e->t[k]=3;e->n[k]=1;e->g[k]=-1;}
 for(int j=0;j<d->m;j++){Mem g=d->g[j];int a=g.a,b=g.b;
  for(int r=0;r<2;r++){ if(r){int p=mir(d,a),q=mir(d,b);if((p==a&&q==b)||(p==b&&q==a))break;a=p;b=q;}
   if(e->m>=128)return 0;
   int k=e->m++;e->a[k]=a;e->b[k]=b;e->t[k]=g.t;e->n[k]=g.n;e->g[k]=j;used[a]=used[b]=1;
   if(a==b||!d->on[a]||!d->on[b])return 0;
   if(badbeam(e->x[a],e->y[a],e->x[b],e->y[b]))return 0;}}
 for(int k=0;k<e->m;k++){double dx=e->x[e->b[k]]-e->x[e->a[k]],dy=e->y[e->b[k]]-e->y[e->a[k]];double L=sqrt(dx*dx+dy*dy);
  if(L<.4999||L>30)return 0;e->L[k]=L;e->c[k]=dx/L;e->s[k]=dy/L;if(k>=12){e->cost+=L*PR[e->t[k]]*e->n[k];e->nb+=e->n[k];}}
 int o[NN],c=0;for(int i=1;i<12;i++)o[c++]=i;for(int i=19;i<NN;i++)if(d->on[i]){if(!used[i])return 0;o[c++]=i;}
 for(int i=1;i<c;i++){int v=o[i],j=i;while(j&&(e->x[o[j-1]]>e->x[v]+1e-9||(fabs(e->x[o[j-1]]-e->x[v])<1e-9&&e->y[o[j-1]]>e->y[v]))){o[j]=o[j-1];j--;}o[j]=v;}
 for(int i=1;i<c;i++)if(fabs(e->x[o[i]]-e->x[o[i-1]])<.05&&fabs(e->y[o[i]]-e->y[o[i-1]])<.05)return 0;
 for(int i=0;i<NN;i++)e->dof[i]=-1;for(int i=0;i<c;i++)e->dof[o[i]]=2*i;e->nd=2*c;
 for(int i=0;i<c;i++)e->fst[2*i]=e->fst[2*i+1]=2*i;
 for(int k=0;k<e->m;k++){int p=e->dof[e->a[k]],q=e->dof[e->b[k]];if(p<0||q<0)continue;int lo=p<q?p:q,hi=p<q?q:p;if(e->fst[hi]>lo)e->fst[hi]=lo;if(e->fst[hi+1]>lo)e->fst[hi+1]=lo;}
 for(int i=0;i<NN;i++)if(d->on[i]&&i>=19){double x=e->x[i],y=e->y[i];if(y<-12.01||y>16.01||x<-12.01||x>60.01||(y<0&&(x<0||x>48)))return 0;
  if((y==0&&x>=0&&x<=48&&fmod(x+1e-6,4)<1e-3))return 0;
  if((fabs(x)<.05||fabs(x-48)<.05)&&(fabs(y+4)<.05||fabs(y+8)<.05))return 0;}
 return 1;}
static double K[104][104],DI[104];
static int factor(const X*e,u128 slack,double tol){
 int n=e->nd;for(int i=0;i<n;i++)memset(K[i]+e->fst[i],0,(i+1-e->fst[i])*8);
 double mx=0;
 for(int k=0;k<e->m;k++){double q=(e->n[k]?EA[e->t[k]==3?1:e->t[k]]*e->n[k]:EA[e->t[k]==3?1:e->t[k]]*1e-8)/e->L[k];if(slack>>k&1)q*=1e-8;
  double c=e->c[k],s=e->s[k],cc=q*c*c,cs=q*c*s,ss=q*s*s;int p=e->dof[e->a[k]],r=e->dof[e->b[k]];
  if(p>=0){K[p][p]+=cc;K[p+1][p]+=cs;K[p+1][p+1]+=ss;}
  if(r>=0){K[r][r]+=cc;K[r+1][r]+=cs;K[r+1][r+1]+=ss;}
  if(p>=0&&r>=0){int hi=p>r?p:r,lo=p>r?r:p;K[hi][lo]-=cc;K[hi][lo+1]-=cs;K[hi+1][lo]-=cs;K[hi+1][lo+1]-=ss;}}
 for(int i=0;i<n;i++)if(K[i][i]>mx)mx=K[i][i];
 for(int i=0;i<n;i++){int fi=e->fst[i];
  for(int j=fi;j<=i;j++){int f=fi>e->fst[j]?fi:e->fst[j];double v=K[i][j];double*p=K[i],*q=K[j];double z=0;for(int k=f;k<j;k++)z+=p[k]*q[k];v-=z;
   if(j<i)K[i][j]=v*DI[j];else{if(v<=mx*tol)return 0;double w=sqrt(v);K[i][i]=w;DI[i]=1/w;}}}
 return 1;}
static void solve(const X*e,double*b){int n=e->nd;
 for(int i=0;i<n;i++){double z=0;double*p=K[i];for(int k=e->fst[i];k<i;k++)z+=p[k]*b[k];b[i]=(b[i]-z)*DI[i];}
 for(int i=n-1;i>=0;i--){double v=b[i]*=DI[i];double*p=K[i];for(int k=e->fst[i];k<i;k++)b[k]-=v*p[k];}}
static void axles(int W,double*ax){double c[4]={2,2,2,2};int l=W-20;for(int i=0;i<4;i++)c[i]+=l/4;for(int i=0;i<l%4;i++)c[3-i]+=1;ax[0]=ax[1]=6;for(int i=0;i<4;i++)ax[2+2*i]=ax[3+2*i]=c[i]/2;}
// evaluates cases lo..hi; um[k] max util, returns max disp, <0 fail
static double THR=1e18,E0=0,KV=1,KC=1;
static double evalc(const X*e,int W,int lo,int hi,u128*mask,double*um){
 double ax[10];axles(W,ax);double w0[104]={0};
 for(int k=0;k<e->m;k++){double w=(e->t[k]==3?.25:WT[e->t[k]])*e->L[k]*e->n[k]/2;int p=e->dof[e->a[k]],q=e->dof[e->b[k]];if(p>=0)w0[p+1]-=w;if(q>=0)w0[q+1]-=w;}
 for(int k=0;k<e->m;k++)um[k]=0;
 int pend[22],np=0;for(int c=lo;c<hi;c++)pend[np++]=c;int it=0;double md=0;
 while(np){ if(++it>60)return -1;u128 M=mask[pend[0]];if(!factor(e,M,0))return -1;int nq=0;int q[22];
  for(int z=0;z<np;z++){int c=pend[z];
   if(THR<1e17&&z%4==3){double S=E0;for(int k=0;k<e->m;k++)if(um[k]>1)S+=KV*((k<12?20:e->L[k]*PR[e->t[k]]*e->n[k])+2)*(um[k]-1);if(S>THR)return -2;}
if(mask[c]!=M){q[nq++]=c;continue;}
   double b[104];memcpy(b,w0,sizeof b);for(int i=0;i<10;i++){int t=c-i;if(t>0&&t<12)b[e->dof[t]+1]-=ax[i];}
   solve(e,b);u128 N=M;double fk[160];
   for(int k=0;k<e->m;k++){int p=e->dof[e->a[k]],r=e->dof[e->b[k]];double u=0,v=0;if(p>=0){u-=b[p];v-=b[p+1];}if(r>=0){u+=b[r];v+=b[r+1];}
    int t=e->t[k]==3?1:e->t[k];double f=EA[t]*(e->n[k]?e->n[k]:1e-8)/e->L[k]*(u*e->c[k]+v*e->s[k]);
    if(t==2){int sl=(M>>k)&1;if(sl){if(f*1e8>1e-7)N&=~((u128)1<<k);f=0;}else if(f<-1e-7)N|=(u128)1<<k;}
    fk[k]=f;}
   if(N!=M){ if(it>25){/*single flips*/u128 df=N^M;N=M^(df&-df);} mask[c]=N;q[nq++]=c;continue;}
   for(int i=0;i<e->nd;i++)if(fabs(b[i])>md)md=fabs(b[i]);
   for(int k=0;k<e->m;k++)if(e->n[k]){double f=fk[k],u=f>=0?f/(lim(e->t[k],e->L[k],0)*e->n[k]):(e->t[k]==2?0:-f/(lim(e->t[k],e->L[k],1)*e->n[k]));if(u>um[k])um[k]=u;}
  }
  memcpy(pend,q,sizeof(int)*nq);np=nq;}
 return md;}
static int fullsim(X e,int verb){u128 mask[22]={0};double um[160];
 for(int W=20;W<=2000;W++){for(int c=0;c<22;c++)for(;;){double md=evalc(&e,W,c,c+1,mask,um);if(md<0||md>1.00001){if(verb)printf("collapse W%d pos%d disp %g\n",W,c,md);return W==20?0:W-1;}
   int b=-1;double bu=1.00001;for(int k=0;k<e.m;k++)if(um[k]>bu){bu=um[k];b=k;}if(b<0)break;
   if(verb)printf("W%d pos%d break k%d %d-%d t%d n%d L%.2f u%.4f\n",W,c,b,e.a[b],e.b[b],e.t[b],e.n[b],e.L[b],bu);
   if(b<12)return W==20?0:W-1;e.n[b]--;}}
 return 2000;}
static void nm(int i,char*s){static const char*f[]={"L1","R1","L2","R2","LB","RB"};if(i<13)sprintf(s,"T%d",i);else if(i<19)strcpy(s,f[i-13]);else sprintf(s,"n%d",i);}
static void wjson(const D*d,const char*fn){X e;expand(d,&e);FILE*f=fopen(fn,"w");fprintf(f,"{\"joints\":{");int c=0;for(int i=19;i<NN;i++)if(d->on[i])fprintf(f,"%s\"n%d\":[%.1f,%.1f]",c++?",":"",i,d->x[i],d->y[i]);fprintf(f,"},\"beams\":[");c=0;
 const char*mt[]={"wood","steel","cable"};for(int k=12;k<e.m;k++)for(int r=0;r<e.n[k];r++){char a[9],b[9];nm(e.a[k],a);nm(e.b[k],b);fprintf(f,"%s[\"%s\",\"%s\",\"%s\"]",c++?",":"",a,b,mt[e.t[k]]);}fprintf(f,"]}\n");fclose(f);}
static void save(const D*d,const char*fn){char t[99];sprintf(t,"%s.t",fn);FILE*f=fopen(t,"wb");fwrite(d,sizeof*d,1,f);fclose(f);rename(t,fn);}
static double r1(double v){return round(v*10)/10+0.0;}
static void base(D*d){memset(d,0,sizeof*d);d->sym=1;for(int i=0;i<13;i++){d->x[i]=4*i;d->on[i]=1;}double fx[]={0,48,0,48,-12,60},fy[]={-4,-4,-8,-8,0,0};for(int i=0;i<6;i++){d->x[13+i]=fx[i];d->y[13+i]=fy[i];d->on[13+i]=1;}d->W=150;}
static void am(D*d,int a,int b,int t,int n){Mem m={a,b,t,n};d->g[d->m++]=m;}
static void setn(D*d,int s,double x,double y){d->on[s]=1;d->x[s]=r1(x);d->y[s]=r1(y);if(d->sym){if(fabs(d->x[s]-24)<.05)d->cen[s]=1,d->x[s]=24;else{d->on[s+1]=1;d->x[s+1]=r1(48-d->x[s]);d->y[s+1]=d->y[s];}}}
static void init(D*d,int kind){base(d);double f[]={-10,14,-7,8,-11,15};double h=f[kind%6];int id[14];int an=0;if(kind%6==2)an=15;if(kind%6==5)an=15;
 double y0=an==15?-8:0;
 for(int i=1;i<=6;i++){double x=4*i;double z=1-pow((x-24)/24,2);double y=kind%6==2?-7:y0+(h-y0)*z;if(fabs(y)<1)y=h>0?1.5:-1.5;id[i]=19+2*(i-1);setn(d,id[i],x,y);}
 int under=h<0;id[0]=an;id[7]=id[5]+1;
 for(int i=0;i<6;i++){am(d,id[i],id[i+1],under?(kind%6==2?1:2):1,under?3:2);}
 for(int i=1;i<=6;i++){am(d,i,id[i],under?1:2,1);if(i<6){am(d,i,id[i+1],0,1);am(d,i+1,id[i],0,1);}}
 }
static u128 cm[22],nm_[22];
static double energy(const D*d,X*e,int*feas,double thr){*feas=0;if(!expand(d,e))return 1e9;
 for(int c=0;c<22;c++)nm_[c]=0;
 double um[160];double E=-2.0*d->W+.02*e->cost;int ok=1;
 if(e->cost>800){ok=0;E+=KC*(e->cost-800);}
 if(e->nb>150){ok=0;E+=5*(e->nb-150);}
 if(E>thr)return 1e9;if(!factor(e,0,1e-8))return 1e9;THR=thr;E0=E;double md=evalc(e,d->W,0,22,nm_,um);THR=1e18;if(md<0)return 1e9;
 if(md>1){ok=0;E+=fmin(5000,300*(md-1)+1);}
 for(int k=0;k<e->m;k++)if(um[k]>1){ok=0;double c=k<12?20:e->L[k]*PR[e->t[k]]*e->n[k];E+=KV*(c+2)*(um[k]-1);}
 *feas=ok;return E;}
static int rn(const D*d){for(;;){int i=R(NN);if(d->on[i])return i;}}
static int near_(const D*d,int a){int b=a;double bs=1e9;for(int t=0;t<5;t++){int c=rn(d);if(c==a)continue;double s=hypot(d->x[c]-d->x[a],d->y[c]-d->y[a])*(.3+U());if(s<bs){bs=s;b=c;}}return b;}
static int un(const D*d){int c[40],n=0;for(int i=19;i<NN;i++)if(d->on[i]&&(!d->sym||d->cen[i]||(i-19)%2==0))c[n++]=i;return n?c[R(n)]:-1;}
static int fs(const D*d){int c[40],n=0;for(int i=19;i<NN;i+=d->sym?2:1)if(!d->on[i])c[n++]=i;return n?c[R(n)]:-1;}
static void del(D*d,int j){d->g[j]=d->g[--d->m];}
static void offn(D*d,int s){d->on[s]=0;if(d->sym){if(!d->cen[s])d->on[s+1]=0;d->cen[s]=0;}}
static int rt(int t){return t;}
static void clean(D*d){for(int r=0;r<3;r++){ int deg[NN]={0};for(int j=0;j<d->m;j++){Mem g=d->g[j];deg[g.a]++;deg[g.b]++;int p=mir(d,g.a),q=mir(d,g.b);if(!((p==g.a&&q==g.b)||(p==g.b&&q==g.a))){deg[p]++;deg[q]++;}}
 for(int i=19;i<NN;i++)if(d->on[i]&&(!d->sym||(i-19)%2==0)&&deg[i]<2){for(int j=d->m-1;j>=0;j--){int a=d->g[j].a,b=d->g[j].b,mi=mir(d,i);if(a==i||b==i||a==mi||b==mi)del(d,j);}offn(d,i);}}}
static int mutate(D*d,double sc){double r=U();
 if(r<.30){int s=un(d);if(s<0)return 0;double q=sc*pow(10,-1.3*U())*3;double x=d->x[s]+(U()*2-1)*q,y=d->y[s]+(U()*2-1)*q;if(U()<.3)x=d->x[s];else if(U()<.3)y=d->y[s];
  if(d->sym){if(d->cen[s])d->y[s]=r1(y);else{d->x[s]=r1(x);d->y[s]=r1(y);d->x[s+1]=r1(48-d->x[s]);d->y[s+1]=d->y[s];}}else{d->x[s]=r1(x);d->y[s]=r1(y);}return 1;}
 if(r<.40){int q=1+R(U()<.5?3:12);d->W+=U()<.5?q:-q;if(d->W<21)d->W=21;return 1;}
 if(!d->m)return 0;
 if(r<.60){int j=R(d->m);if(U()<.6){d->g[j].n+=U()<.5?1:-1;if(d->g[j].n<1){del(d,j);clean(d);}}else{int t=R(3);int o=d->g[j].t;if(t==o)return 0;double cp[3]={40,200,100};d->g[j].t=t;int n=(int)round(d->g[j].n*cp[o]/cp[t]+U()-.5);d->g[j].n=n<1?1:n;}
  if(U()<.3){int k=R(d->m);d->g[k].n+=U()<.5?1:-1;if(d->g[k].n<1)d->g[k].n=1;}return 1;}
 if(r<.70){if(d->m>=70+70*!d->sym)return 0;int a=rn(d),b=near_(d,a);if(a==b)return 0;am(d,a,b,U()<.45?0:U()<.6?2:1,1);if(U()<.4){del(d,R(d->m-1));clean(d);}return 1;}
 if(r<.79){del(d,R(d->m));clean(d);return 1;}
 if(r<.89){int j=R(d->m);int a=U()<.5?d->g[j].a:d->g[j].b,o=d->g[j].a+d->g[j].b-a;int b=U()<.5?near_(d,o):near_(d,a);if(b==o)return 0;d->g[j].a=o;d->g[j].b=b;clean(d);return 1;}
 if(r<.93){int j=R(d->m);int s=fs(d);if(s<0||d->m>70+70*!d->sym)return 0;Mem g=d->g[j];double f=.3+.4*U();double x=d->x[g.a]*(1-f)+d->x[g.b]*f+(U()-.5),y=d->y[g.a]*(1-f)+d->y[g.b]*f+U()-.5;if(d->sym&&fabs(x-24)<.6)x=24;setn(d,s,x,y);d->g[j].b=s;am(d,s,g.b,g.t,g.n);int c=near_(d,s);if(c!=s&&c!=g.a&&c!=g.b)am(d,s,c,U()<.6?0:R(3),1);return 1;}
 if(r<.95){int s=fs(d);if(s<0||d->m>70+70*!d->sym)return 0;int a=rn(d);double x=d->x[a]+(U()-.5)*10,y=d->y[a]+(U()-.5)*10;if(d->sym&&fabs(x-24)<.6)x=24;setn(d,s,x,y);int c=2+R(2);for(int i=0;i<c;i++){int b=near_(d,s);if(b!=s)am(d,s,b,R(3),1);}return 1;}
 {int s=un(d);if(s<0)return 0;int b=near_(d,s);if(b==s)return 0;int ms=mir(d,s),mb=mir(d,b);if(b==ms)return 0;
  for(int j=d->m-1;j>=0;j--){Mem*g=&d->g[j];if(U()<.0)continue;if(g->a==s)g->a=b;else if(g->a==ms)g->a=mb;if(g->b==s)g->b=b;else if(g->b==ms)g->b=mb;if(g->a==g->b)del(d,j);}
  offn(d,s);clean(d);return 1;}
}
int main(int c,char**v){
 if(!strcmp(v[1],"sim")){D d;FILE*f=fopen(v[2],"rb");fread(&d,sizeof d,1,f);X e;expand(&d,&e);printf("W%d cost%.2f nb%d sim=%d\n",d.W,e.cost,e.nb,fullsim(e,1));if(c>3)wjson(&d,v[3]);return 0;}
 int seed=atoi(v[1]);double secs=atof(v[2]);double T0=atof(v[3]);const char*from=c>4?v[4]:"-";int asym=c>5?atoi(v[5]):0;
 rs=seed*7919ULL+12345;for(int i=0;i<20;i++)U();
 D d,b,n;static X e;if(from[0]=='-')init(&d,seed%6);else{FILE*f=fopen(from,"rb");fread(&d,sizeof d,1,f);fclose(f);
  if(asym&&d.sym){expand(&d,&e);D q=d;q.sym=0;q.m=0;for(int k=12;k<e.m;k++)am(&q,e.a[k],e.b[k],e.t[k],e.n[k]);memset(q.cen,0,sizeof q.cen);d=q;}}
 char fn[99];sprintf(fn,"o%d.bin",seed);
 double t0=now();int bw=0;double bc=1e9;int fe;long it=0,ac=0;double E=0;double fr=0;D cur=d;int ph=-1;
 for(;;it++){ if(it%64==0){fr=(now()-t0)/secs;if(fr>=1)break;double g=fr/.93;if(g>1)g=1;KV=4*pow(10,g);KC=3*pow(6,g);if(from[0]!='-'){KV=fmax(KV,3);}
    E=energy(&cur,&e,&fe,1e18);if(it==0)fprintf(stderr,"init E %g\n",E);
    int p=(int)(fr*10);if(p!=ph){ph=p;printf("s%d fr%.2f it%ld ac%ld W%d E%.1f cost%.0f best%d\n",seed,fr,it,ac,cur.W,E,e.cost,bw);fflush(stdout);}}
  double T=T0*pow(.15/T0,fmin(1,fr/.93));
  n=cur;int k=1+(U()<.25);int ok=1;for(int i=0;i<k;i++)ok&=mutate(&n,fmax(.15,1-fr));if(!ok)continue;
  double th=E-T*log(U()+1e-300);double En=energy(&n,&e,&fe,th);
  if(fe&&(n.W>bw||(n.W==bw&&e.cost<bc-.05))){if(n.W>bw||fr>.5){int s=fullsim(e,0);if(s>=n.W){bw=n.W;bc=e.cost;b=n;save(&b,fn);}}}
  if(En<=th){cur=n;E=En;ac++;}
 }
 printf("DONE s%d it%ld best %d cost %.1f\n",seed,it,bw,bc);
}
