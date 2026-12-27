#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#define F 19
#define MJ 40
#define MN (F+MJ)
#define MB 260
#define MD (2*MN)
typedef struct{int a,b,m,n;}Beam;
typedef struct{int nj,nb,sym;double x[MN],y[MN];int mir[MN];Beam b[MB];}G; // joints F..F+nj-1 ; beams full list, with mirrored partner found by search
static const double PR[4]={1,5,1.5,0},WT[4]={.05,.1,.02,.25},EA[4]={10000,80000,20000,80000};
static unsigned long long rs=1;static inline double rnd(){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return (rs>>11)*(1.0/9007199254740992.0);}
static int ri(int n){return (int)(rnd()*n);}
static double gs(){return sqrt(-2*log(rnd()+1e-300))*cos(6.2831853*rnd());}
static void fixedj(G*g){for(int i=0;i<13;i++){g->x[i]=4*i;g->y[i]=0;g->mir[i]=12-i;}
 double q[6][2]={{0,-4},{48,-4},{0,-8},{48,-8},{-12,0},{60,0}};for(int i=0;i<6;i++){g->x[13+i]=q[i][0];g->y[13+i]=q[i][1];g->mir[13+i]=13+(i^1);}}
static int isfix(int i){return i==0||i==12||(i>=13&&i<19);}
static double len(G*g,int a,int b){return hypot(g->x[a]-g->x[b],g->y[a]-g->y[b]);}
static double cost(G*g){double c=0;for(int i=0;i<g->nb;i++)c+=PR[g->b[i].m]*g->b[i].n*len(g,g->b[i].a,g->b[i].b);return c;}
static int geo(G*g){int c=0;if(g->nj>40)return 0;
 for(int i=F;i<F+g->nj;i++){double x=g->x[i],y=g->y[i];if(x<-12||x>60||y<-12||y>16)return 0;if(y<0&&(x<0||x>48))return 0;
  for(int j=0;j<i;j++)if(fabs(x-g->x[j])<.05&&fabs(y-g->y[j])<.05)return 0;}
 for(int i=0;i<g->nb;i++){int a=g->b[i].a,b=g->b[i].b;c+=g->b[i].n;double L=len(g,a,b);if(L<.5||L>30)return 0;
  for(int s=0;s<2;s++){double xa=s?48-g->x[a]:g->x[a],xb=s?48-g->x[b]:g->x[b],ya=g->y[a],yb=g->y[b];
   if(xa>xb){double t=xa;xa=xb;xb=t;t=ya;ya=yb;yb=t;}
   if(xa<0&&yb<0){if(xb<=0)return 0;double yy=ya+(yb-ya)*(0-xa)/(xb-xa);if(yy<-1e-9)return 0;}}}
 return c<=150;}
// ---- FE
static int nd,dof[MN][2],fst[MD];static double A[MD][MD],D[MD];
typedef struct{int a,b,m,n;double c,s,k,L,capt,capc,w;int slack,dead;}El;
static El el[MB+12+160];static int ne;
static void setup(G*g){ne=0;int tot=F+g->nj,o[MN],n=0;for(int i=0;i<tot;i++){dof[i][0]=dof[i][1]=-1;if(!isfix(i))o[n++]=i;}
 for(int i=1;i<n;i++){int t=o[i],j=i;while(j&&g->x[o[j-1]]>g->x[t]){o[j]=o[j-1];j--;}o[j]=t;}
 for(int i=0;i<n;i++){dof[o[i]][0]=2*i;dof[o[i]][1]=2*i+1;}nd=2*n;
 for(int i=0;i<nd;i++)fst[i]=i&~1;
 for(int i=0;i<12+g->nb;i++){El*e=el+ne++;if(i<12){e->a=i;e->b=i+1;e->m=3;e->n=1;}else{Beam*b=g->b+i-12;e->a=b->a;e->b=b->b;e->m=b->m;e->n=b->n;}
  double L=e->L=len(g,e->a,e->b);e->c=(g->x[e->b]-g->x[e->a])/L;e->s=(g->y[e->b]-g->y[e->a])/L;e->k=e->n*EA[e->m]/L;e->w=e->n*WT[e->m]*L;e->slack=e->dead=0;
  double t[4]={40,200,100,150},c[4]={fmin(40,1000/L/L),fmin(200,6000/L/L),1e18,150};e->capt=e->n*t[e->m];e->capc=e->n*c[e->m];
  int p=dof[e->a][0],q=dof[e->b][0];if(p>=0&&q>=0){if(p>q){int z=p;p=q;q=z;}for(int r=0;r<2;r++)if(fst[q+r]>p)fst[q+r]=p;}}}
static int factor(){double mx=0;for(int i=0;i<nd;i++)memset(A[i]+fst[i],0,sizeof(double)*(i-fst[i]+1));
 for(int i=0;i<ne;i++){El*e=el+i;double k=e->k*((e->slack||e->dead)?1e-8:1);int d[4]={dof[e->a][0],dof[e->a][1],dof[e->b][0],dof[e->b][1]};double v[4]={-e->c,-e->s,e->c,e->s};
  for(int r=0;r<4;r++)if(d[r]>=0)for(int q=0;q<4;q++)if(d[q]>=0&&d[q]<=d[r])A[d[r]][d[q]]+=k*v[r]*v[q];}
 for(int i=0;i<nd;i++)if(A[i][i]>mx)mx=A[i][i];
 for(int i=0;i<nd;i++){for(int j=fst[i];j<i;j++){int l=fst[i]>fst[j]?fst[i]:fst[j];double s=A[i][j];double*p=A[i],*q=A[j];double t=0;for(int k=l;k<j;k++)t+=p[k]*q[k];A[i][j]=(s-t)*D[j];}
  double t=0;for(int k=fst[i];k<i;k++)t+=A[i][k]*A[i][k];t=A[i][i]-t;if(t<1e-14*mx)return 0;if(t<1e-9*mx){int r=1;(void)r;}D[i]=1/sqrt(t);A[i][i]=sqrt(t);}
 return 1;}
static double minpiv(){double a=1e300,b=0;for(int i=0;i<nd;i++){double p=A[i][i]*A[i][i];if(p<a)a=p;if(p>b)b=p;}return a/b;}
static void solve(double*b){for(int i=0;i<nd;i++){double t=0;for(int k=fst[i];k<i;k++)t+=A[i][k]*b[k];b[i]=(b[i]-t)*D[i];}
 for(int i=nd-1;i>=0;i--){b[i]*=D[i];double t=b[i];for(int k=fst[i];k<i;k++)b[k]-=A[i][k]*t;}}
static inline double force(El*e,double*u){double d=0;int p=dof[e->a][0],q=dof[e->b][0];if(q>=0)d+=e->c*u[q]+e->s*u[q+1];if(p>=0)d-=e->c*u[p]+e->s*u[p+1];return d*e->k*((e->slack||e->dead)?1e-8:1);}
static int worstp=10;
static void deadload(double*w){memset(w,0,sizeof(double)*nd);for(int i=0;i<ne;i++)if(!el[i].dead){int p=dof[el[i].a][1],q=dof[el[i].b][1];if(p>=0)w[p]-=el[i].w/2;if(q>=0)w[q]-=el[i].w/2;}}
// returns max W (continuous), early exit if below thr
static double evalW(G*g,double hi,double thr){setup(g);if(!factor())return 0;if(minpiv()<1e-8)return 0;
 double w[MD],u0[MD],u1[MD],q=(hi-12)/4;deadload(w);int wp=worstp;
 for(int z=0;z<22;z++){int p=z==0?worstp:(z<=worstp?z-1:z);
  int again=0,it=0;
  while(1){memcpy(u0,w,sizeof(double)*nd);memset(u1,0,sizeof(double)*nd);
   for(int k=0;k<10;k++){int t=p-k;if(t>0&&t<12){int d=dof[t][1];if(k<2)u0[d]-=6;else u1[d]-=.5;}}
   solve(u0);solve(u1);
   int ch=0;double wv=0;int wi=-1;double lim=1e9;
   for(int i=0;i<ne;i++){El*e=el+i;double a=force(e,u0),b=force(e,u1);double f=a+q*b;
    if(e->m==2){int bad=e->slack?(f>1e-7*1e-0):(f<-1e-7);if(bad){ch++;double v=fabs(f)*(e->slack?1e8:1);if(v>wv){wv=v;wi=i;}if(it<7)e->slack^=1;}if(e->slack)continue;}
    if(b>1e-12){double l=(e->capt-a)/b;if(l<lim)lim=l;}else if(b<-1e-12){double l=(-e->capc-a)/b;if(l<lim)lim=l;}
    if(a>e->capt||a<-e->capc)lim=0;}
   if(ch){if(it>=7&&wi>=0)el[wi].slack^=1;if(++it>25)return 0;if(!factor())return 0;continue;}
   for(int i=0;i<nd;i++){double a=u0[i],b=u1[i];if(fabs(a)>1)lim=0;else if(b>1e-12)lim=fmin(lim,(1-a)/b);else if(b<-1e-12)lim=fmin(lim,(-1-a)/b);}
   if(lim<q-1e-9){q=lim;wp=p;if(q<=2)return 0;if(12+4*q<thr){worstp=p;return 12+4*q;}if(++again>6)break;it=0;continue;}
   break;}}
 worstp=wp;return 12+4*q;}
// exact
static int exact(G*g,int verb){G*h=malloc(sizeof(G));*h=*g;setup(h);
 // expand
 int n0=ne;El t[MB+12];memcpy(t,el,sizeof(El)*n0);ne=0;for(int i=0;i<n0;i++)for(int k=0;k<t[i].n;k++){el[ne]=t[i];double r=1.0/t[i].n;el[ne].n=1;el[ne].k*=r;el[ne].w*=r;el[ne].capt*=r;el[ne].capc*=r;ne++;}
 free(h);double w[MD],u[MD];
 for(int W=20;W<=2000;W++){int ld=W-20;double car[4];for(int c=0;c<4;c++)car[c]=2+ld/4+((ld%4)>(3-c));
  for(int p=0;p<22;p++){while(1){int it=0;
    while(1){if(!factor())return W>20?W-1:0;deadload(u);for(int k=0;k<10;k++){int j=p-k;if(j>0&&j<12)u[dof[j][1]]-=k<2?6:car[(k-2)/2]/2;}solve(u);
     int ch=0,wi=-1;double wv=0;for(int i=0;i<ne;i++){El*e=el+i;if(e->m!=2||e->dead)continue;double f=force(e,u);int bad=e->slack?f>1e-7:f<-1e-7;if(bad){ch++;double v=fabs(f)*(e->slack?1e8:1);if(v>wv)wv=v,wi=i;if(it<12)e->slack^=1;}}
     if(!ch)break;if(it>=12)el[wi].slack^=1;if(++it>200)break;}
    for(int i=0;i<nd;i++)if(fabs(u[i])>1.00001){if(verb)printf("W%d p%d displacement\n",W,p);return W>20?W-1:0;}
    double br=1.00001;int bi=-1;for(int i=0;i<ne;i++){El*e=el+i;if(e->dead||e->slack)continue;double f=force(e,u),r=f>0?f/e->capt:-f/e->capc;if(r>br*(bi<0?1:1+1e-9))br=r,bi=i;}
    if(bi<0)break;if(verb)printf("W%d p%d breaks el%d m%d %.4f\n",W,p,bi-12,el[bi].m,br);
    if(bi<12)return W>20?W-1:0;el[bi].dead=1;}}}
 return 2000;}
static const char*FN[F]={"T0","T1","T2","T3","T4","T5","T6","T7","T8","T9","T10","T11","T12","L1","R1","L2","R2","LB","RB"};
static void nm(int i,char*s){if(i<F)strcpy(s,FN[i]);else sprintf(s,"j%d",i-F);}
static const char*MT[3]={"wood","steel","cable"};
static void save(G*g,const char*fn){char tn[300];sprintf(tn,"%s.tmp",fn);FILE*f=fopen(tn,"w");fprintf(f,"{\"joints\":{");for(int i=0;i<g->nj;i++)fprintf(f,"%s\"j%d\":[%.1f,%.1f]",i?",":"",i,g->x[F+i]+0.0,g->y[F+i]+0.0);
 fprintf(f,"},\n\"beams\":[");int c=0;char a[9],b[9];for(int i=0;i<g->nb;i++)for(int k=0;k<g->b[i].n;k++){nm(g->b[i].a,a);nm(g->b[i].b,b);fprintf(f,"%s[\"%s\",\"%s\",\"%s\"]",c++?",\n":"",a,b,MT[g->b[i].m]);}fprintf(f,"]}\n");fclose(f);rename(tn,fn);}
// raw text for reload
static void saver(G*g,const char*fn){FILE*f=fopen(fn,"w");fprintf(f,"%d %d\n",g->nj,g->nb);for(int i=F;i<F+g->nj;i++)fprintf(f,"%.1f %.1f\n",g->x[i],g->y[i]);for(int i=0;i<g->nb;i++)fprintf(f,"%d %d %d %d\n",g->b[i].a,g->b[i].b,g->b[i].m,g->b[i].n);fclose(f);}
static double R1(double v){return round(v*10)/10;}
static int loadr(G*g,const char*fn,int sym){FILE*f=fopen(fn,"r");if(!f)return 0;memset(g,0,sizeof*g);fixedj(g);g->sym=sym;if(fscanf(f,"%d %d",&g->nj,&g->nb)!=2)return 0;for(int i=F;i<F+g->nj;i++){fscanf(f,"%lf %lf",&g->x[i],&g->y[i]);g->x[i]=R1(g->x[i]);g->y[i]=R1(g->y[i]);}for(int i=0;i<g->nb;i++)fscanf(f,"%d %d %d %d",&g->b[i].a,&g->b[i].b,&g->b[i].m,&g->b[i].n);fclose(f);
 for(int i=F;i<F+g->nj;i++){g->mir[i]=i;for(int j=F;j<F+g->nj;j++)if(fabs(g->x[i]+g->x[j]-48)<.01&&fabs(g->y[i]-g->y[j])<.01)g->mir[i]=j;}return 1;}
static int findb(G*g,int a,int b,int m){for(int i=0;i<g->nb;i++){Beam*q=g->b+i;if(q->m==m&&((q->a==a&&q->b==b)||(q->a==b&&q->b==a)))return i;}return -1;}
static void delb(G*g,int i){g->b[i]=g->b[--g->nb];}
static void add1(G*g,int a,int b,int m,int n){if(a==b)return;int i=findb(g,a,b,m);if(i>=0){g->b[i].n+=n;if(g->b[i].n<=0)delb(g,i);}else if(n>0&&g->nb<MB-2&&!(isfix(a)&&isfix(b)))g->b[g->nb++]=(Beam){a,b,m,n};}
static void addb(G*g,int a,int b,int m,int n){add1(g,a,b,m,n);if(g->sym){int c=g->mir[a],d=g->mir[b];if(!((c==a&&d==b)||(c==b&&d==a)))add1(g,c,d,m,n);}}
static int newj(G*g,double x,double y){x=R1(x);y=R1(y);int i=F+g->nj;if(g->nj>=39)return -1;if(g->sym&&fabs(x-24)>.05){g->x[i]=x;g->y[i]=y;g->x[i+1]=R1(48-x);g->y[i+1]=y;g->mir[i]=i+1;g->mir[i+1]=i;g->nj+=2;}else{g->x[i]=x;g->y[i]=y;g->mir[i]=i;g->nj++;}return i;}
static void remj(G*g,int j){for(int i=g->nb-1;i>=0;i--)if(g->b[i].a==j||g->b[i].b==j)delb(g,i);int l=F+g->nj-1;if(j!=l){g->x[j]=g->x[l];g->y[j]=g->y[l];int m=g->mir[l];g->mir[j]=m==l?j:m;if(m!=l)g->mir[m]=j;for(int i=0;i<g->nb;i++){if(g->b[i].a==l)g->b[i].a=j;if(g->b[i].b==l)g->b[i].b=j;}}g->nj--;}
static void clean(G*g){int ch=1;while(ch){ch=0;for(int j=F+g->nj-1;j>=F;j--){int d=0;for(int i=0;i<g->nb;i++)d+=(g->b[i].a==j||g->b[i].b==j);if(d<2){if(g->mir[j]>=F+g->nj)g->mir[j]=j;int m=g->mir[j];if(m!=j){g->mir[m]=m;}remj(g,j);ch=1;break;}}}}
static void pairfix(G*g){/* after asymmetrical removal in sym mode handled by symmetry of deletes */}
static int nearj(G*g,int a,double R){int c[MN],n=0;for(int i=0;i<F+g->nj;i++)if(i!=a){double L=len(g,a,i);if(L>=.5&&L<R)c[n++]=i;}return n?c[ri(n)]:-1;}
static int rfree(G*g){return g->nj?F+ri(g->nj):-1;}
static void resize(G*g,int dir){if(!g->nb)return;Beam b=g->b[ri(g->nb)];double r=rnd();
 if(r<.5){addb(g,b.a,b.b,b.m,dir?dir:(rnd()<.5?1:-1));}
 else{int m=ri(3),n=1;double cp[3]={40,200,100};n=(int)round(b.n*cp[b.m]/cp[m]*(.6+.8*rnd()));if(n<1)n=1;if(rnd()<.3)addb(g,b.a,b.b,b.m,-1);else addb(g,b.a,b.b,b.m,-b.n);addb(g,b.a,b.b,m,n);}}
static void movej(G*g,double sc){int j=rfree(g);if(j<0)return;int m=g->mir[j];double s=rnd()<.4?.1:sc*rnd();double dx=gs()*s,dy=gs()*s;if(s==.1){dx=(ri(3)-1)*.1;dy=(ri(3)-1)*.1;}
 if(g->sym&&m==j)dx=0;g->x[j]=R1(g->x[j]+dx);g->y[j]=R1(g->y[j]+dy);if(g->sym&&m!=j){g->x[m]=R1(48-g->x[j]);g->y[m]=g->y[j];}}
static void mutate(G*g,double sc,double topo){double r=rnd();
 if(r<.42){movej(g,sc);if(rnd()<.3)movej(g,sc);if(rnd()<.2)resize(g,0);}
 else if(r<1-topo){resize(g,0);if(rnd()<.6)resize(g,rnd()<.5?-1:1);if(rnd()<.25)movej(g,sc);}
 else{r=rnd();
  if(r<.3){int a=rnd()<.7?rfree(g):ri(F);if(a<0)return;int b=nearj(g,a,14);if(b<0)return;int m=ri(3);addb(g,a,b,m,1);if(rnd()<.5)resize(g,-1);}
  else if(r<.5){if(!g->nb)return;Beam b=g->b[ri(g->nb)];addb(g,b.a,b.b,b.m,-b.n);}
  else if(r<.72){if(!g->nb)return;Beam b=g->b[ri(g->nb)];if(rnd()<.5){int t=b.a;b.a=b.b;b.b=t;}int c=nearj(g,b.a,16);if(c<0)return;addb(g,b.a,b.b,b.m,-b.n);addb(g,b.a,c,b.m,b.n);}
  else if(r<.86){if(!g->nb)return;Beam b=g->b[ri(g->nb)];double t=.25+.5*rnd();double x=g->x[b.a]*(1-t)+g->x[b.b]*t+gs()*.5,y=g->y[b.a]*(1-t)+g->y[b.b]*t+gs()*.5;if(g->sym&&fabs(x-24)<1)x=24;int j=newj(g,x,y);if(j<0)return;addb(g,b.a,b.b,b.m,-b.n);addb(g,b.a,j,b.m,b.n);addb(g,b.b,j,b.m,b.n);int c=nearj(g,j,9);if(c>=0&&c!=b.a&&c!=b.b)addb(g,j,c,rnd()<.6?0:2,1);}
  else{int j=rfree(g);if(j<0)return;int k=nearj(g,j,8);if(k<0)return;int m=g->mir[j];if(g->sym&&(k==m||(m==j&&g->mir[k]!=k)))return;
   Beam t[MB];int n=0;for(int i=0;i<g->nb;i++)if(g->b[i].a==j||g->b[i].b==j){Beam b=g->b[i];if(b.a!=j){b.b=b.a;b.a=j;}t[n++]=b;}
   for(int i=0;i<n;i++)addb(g,j,t[i].b,t[i].m,-t[i].n);
   for(int i=0;i<n;i++)if(t[i].b!=k&&t[i].b!=m)addb(g,k,t[i].b,t[i].m,t[i].n);}
 }}
static void start(G*g){memset(g,0,sizeof*g);fixedj(g);g->sym=1;int ty=ri(3);double top,b0;int ea;
 if(ty==0){top=1+rnd()*9;ea=15;b0=-8;}else if(ty==1){top=-6-rnd()*5;ea=rnd()<.5?0:13;b0=ea?-4:0;}else{top=3+rnd()*8;ea=13;b0=-4;}
 int m=ty==1?2:(rnd()<.5?0:1),n=ty==1?2:(m?1:4),pj=ea;
 for(int i=0;i<6;i++){double x=2+4*i,s=x*(48-x)/576;double y=b0+(top-b0)*s;if(fabs(y)<.6)y=y<0?-.6:.6;int j=newj(g,x,y);addb(g,pj,j,m,n);int wm=0;addb(g,j,i,wm,2);addb(g,j,i+1,wm,2);pj=j;}
 addb(g,pj,g->mir[pj],m,n);}
int main(int c,char**v){if(!strcmp(v[1],"x")){G*g=malloc(sizeof(G));loadr(g,v[2],0);printf("geo %d cost %.2f smooth %.2f exact %d joints %d\n",geo(g),cost(g),evalW(g,3000,0),exact(g,1),g->nj);return 0;}
 // sa seed secs T0 T1 out sym [in]
 int seed=atoi(v[1]);double secs=atof(v[2]),T0=atof(v[3]),T1=atof(v[4]);int sym=atoi(v[6]);rs=seed*0x9E3779B97F4A7C15ULL+88172645463325252ULL;for(int i=0;i<20;i++)rnd();
 G cur,best,t;double fc=-1e9,fb=-1e9;if(c>7){if(!loadr(&cur,v[7],sym))return 1;}else{G z;double bz=-1;for(int i=0;i<150;i++){start(&z);if(!geo(&z))continue;double w=evalW(&z,3000,0);double k=w-.5*fmax(0,cost(&z)-800);if(w>25&&(k>bz||bz<0)&&(i<30||bz<0)){bz=k;cur=z;}if(i>=20&&bz>0)break;}if(bz<0){printf("nostart\n");return 1;}}
 best=cur;double Wc=evalW(&cur,3000,0);struct timespec s,q;clock_gettime(CLOCK_MONOTONIC,&s);long it=0;double T=T0,fr=0,lamhi=1;int bx=-1;double bcost=1e9;
 #define OBJ(W,C) ((W)-((C)>800?lamhi*((C)-800):.12*((C)-800)))
 fc=OBJ(Wc,cost(&cur));char rn[300];sprintf(rn,"%s.r",v[5]);
 while(1){if(it%64==0){clock_gettime(CLOCK_MONOTONIC,&q);fr=((q.tv_sec-s.tv_sec)+1e-9*(q.tv_nsec-s.tv_nsec))/secs;if(fr>=1)break;T=T0*pow(T1/T0,fr);lamhi=1+3*fr;fc=OBJ(Wc,cost(&cur));}
  it++;t=cur;mutate(&t,.15+1.5*(1-fr)*(1-fr),T0<3?.12:.25);clean(&t);if(!geo(&t))continue;double C=cost(&t);if(C>800+80*(1-fr)*(1-fr)&&C>cost(&cur))continue;
  double thr=fc+T*log(rnd()+1e-300);double need=thr-OBJ(0,C);
  double W=evalW(&t,fmax(Wc*1.3,Wc+60),need);if(W<20||W<need)continue;
  cur=t;Wc=W;fc=OBJ(W,C);
  if(C<=800&&W>fb-1.5){int e=0;if(W>fb||(fr>.6)){if(fr>.5){e=exact(&cur,0);if(e>bx||(e==bx&&C<bcost-.05)){bx=e;bcost=C;best=cur;save(&best,v[5]);saver(&best,rn);}if(W>fb)fb=W;}else{fb=W;best=cur;}}}
 }
 if(bx<0){bx=exact(&best,0);save(&best,v[5]);saver(&best,rn);}
 printf("seed %d it %ld smooth %.2f exact %d cost %.1f nj %d nb %d\n",seed,it,fb,bx,cost(&best),best.nj,best.nb);}
