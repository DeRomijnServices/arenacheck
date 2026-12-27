// usage: sa start.txt out.txt seed seconds sym T0 T1 | sa -x design.txt (exact sim)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <stdint.h>
#define NF 6
#define J0 19
#define MJ 59
#define MB 150
typedef struct{int nj,nb;double x[MJ],y[MJ];int mj[MJ];short a[MB],b[MB],n[MB],m[MB],mb[MB];}D;
static const double PR[4]={1,5,1.5,0},WT[4]={.05,.1,.02,.25},EA[4]={1e4,8e4,2e4,8e4};
static const double BUD=800.0;
static uint64_t S;static inline uint64_t rn(){S^=S<<13;S^=S>>7;S^=S<<17;return S*2685821657736338717ULL;}
static inline double U(){return (rn()>>11)*(1.0/9007199254740992.0);}
static inline int R(int n){return (int)(U()*n);}
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static int fixedj(int i){return i==0||i==12||(i>=13&&i<19);}
static void base(D*d){memset(d,0,sizeof*d);for(int i=0;i<13;i++){d->x[i]=4*i;d->mj[i]=12-i;}
 double fx[6]={0,48,0,48,-12,60},fy[6]={-4,-4,-8,-8,0,0};int m[6]={14,13,16,15,18,17};
 for(int i=0;i<6;i++){d->x[13+i]=fx[i];d->y[13+i]=fy[i];d->mj[13+i]=m[i];}d->nj=19;}
static double len(D*d,int i){return hypot(d->x[d->a[i]]-d->x[d->b[i]],d->y[d->a[i]]-d->y[d->b[i]]);}
static double cost(D*d){double c=0;for(int i=0;i<d->nb;i++)c+=len(d,i)*PR[d->m[i]]*d->n[i];return c;}
static double climit(int m,double L){if(m==0)return fmin(40,1000/(L*L));if(m==1)return fmin(200,6000/(L*L));if(m==3)return 150;return 0;}
static const double TL[4]={40,200,100,150};
static int valid(D*d){int t=0;if(d->nj>MJ)return 0;
 for(int i=J0;i<d->nj;i++){double x=d->x[i],y=d->y[i];if(x<-12||x>60||y<-12||y>16)return 0;if(y<0&&(x<0||x>48))return 0;
  for(int j=0;j<i;j++)if(fabs(x-d->x[j])<.05&&fabs(y-d->y[j])<.05)return 0;}
 for(int i=0;i<d->nb;i++){int a=d->a[i],b=d->b[i];if(a==b)return 0;t+=d->n[i];double L=len(d,i);if(L<.5||L>30)return 0;
  if(fmin(d->y[a],d->y[b])<0&&(fmin(d->x[a],d->x[b])<0||fmax(d->x[a],d->x[b])>48))return 0;}
 return t<=150;}
#define MD 104
typedef struct{int ne,n;int dof[MJ];int A[MB+12],B[MB+12];int m[MB+12];double c[MB+12],s[MB+12],k[MB+12],lt[MB+12],lc[MB+12],w[MB+12],L[MB+12];int fst[MD];double nn[MB+12];int alive[MB+12];}P;
static void prep(D*d,P*p,int each){ // each: expand multiplicity
 int ord[MJ],no=0;for(int i=0;i<d->nj;i++){p->dof[i]=-1;if(!fixedj(i))ord[no++]=i;}
 for(int i=1;i<no;i++){int o=ord[i],j=i;double v=d->x[o]+1e-3*d->y[o];while(j>0&&d->x[ord[j-1]]+1e-3*d->y[ord[j-1]]>v){ord[j]=ord[j-1];j--;}ord[j]=o;}
 for(int i=0;i<no;i++)p->dof[ord[i]]=2*i;p->n=2*no;int e=0;
 for(int i=0;i<12;i++){p->A[e]=i;p->B[e]=i+1;p->m[e]=3;p->nn[e]=1;e++;}
 for(int i=0;i<d->nb;i++)for(int r=0;r<(each?d->n[i]:1);r++){p->A[e]=d->a[i];p->B[e]=d->b[i];p->m[e]=d->m[i];p->nn[e]=each?1:d->n[i];e++;}
 p->ne=e;for(int i=0;i<p->n;i++)p->fst[i]=i&~1;
 for(int i=0;i<e;i++){int a=p->A[i],b=p->B[i],m=p->m[i];double dx=d->x[b]-d->x[a],dy=d->y[b]-d->y[a],L=hypot(dx,dy);p->L[i]=L;p->c[i]=dx/L;p->s[i]=dy/L;p->k[i]=EA[m]/L*p->nn[i];p->lt[i]=TL[m]*p->nn[i];p->lc[i]=climit(m,L)*p->nn[i];p->w[i]=WT[m]*L*p->nn[i];p->alive[i]=1;
  int u=p->dof[a],v=p->dof[b];if(u>=0&&v>=0){int lo=u<v?u:v,hi=u<v?v:u;for(int q=0;q<2;q++)if(p->fst[hi+q]>lo)p->fst[hi+q]=lo;}}
}
typedef struct{double K[MD][MD];double id[MD];int ok;char st[MB+12];}F;
static F Fs[24];static int nF;
static void factor(P*p,F*f,const char*st){int n=p->n;memcpy(f->st,st,p->ne);for(int i=0;i<n;i++)memset(&f->K[i][p->fst[i]],0,(i-p->fst[i]+1)*8);
 double mx=0;
 for(int e=0;e<p->ne;e++){double k=p->k[e];if(!st[e])k*=1e-8;int u=p->dof[p->A[e]],v=p->dof[p->B[e]];double c=p->c[e],s=p->s[e],cc=k*c*c,cs=k*c*s,ss=k*s*s;
  if(u>=0){f->K[u][u]+=cc;f->K[u+1][u]+=cs;f->K[u+1][u+1]+=ss;}if(v>=0){f->K[v][v]+=cc;f->K[v+1][v]+=cs;f->K[v+1][v+1]+=ss;}
  if(u>=0&&v>=0){int h=u>v?u:v,l=u>v?v:u;f->K[h][l]-=cc;f->K[h][l+1]-=cs;f->K[h+1][l]-=cs;f->K[h+1][l+1]-=ss;}}
 for(int i=0;i<n;i++)if(f->K[i][i]>mx)mx=f->K[i][i];
 f->ok=1;
 for(int i=0;i<n;i++){double*a=f->K[i];int fi=p->fst[i];for(int j=fi;j<i;j++){double*b=f->K[j];int s=fi>p->fst[j]?fi:p->fst[j];double t=a[j];for(int q=s;q<j;q++)t-=a[q]*b[q];a[j]=t*f->id[j];}
  double t=a[i];for(int q=fi;q<i;q++)t-=a[q]*a[q];if(t<1e-13*mx){f->ok=0;return;}t=sqrt(t);a[i]=t;f->id[i]=1/t;}}
static void solve(P*p,F*f,double*b){int n=p->n;for(int i=0;i<n;i++){double t=b[i],*a=f->K[i];for(int q=p->fst[i];q<i;q++)t-=a[q]*b[q];b[i]=t*f->id[i];}
 for(int i=n-1;i>=0;i--){double t=b[i]*=f->id[i],*a=f->K[i];for(int q=p->fst[i];q<i;q++)b[q]-=a[q]*t;}}
static inline double force(P*p,int e,const double*u){int a=p->dof[p->A[e]],b=p->dof[p->B[e]];double x=0,y=0;if(b>=0){x=u[b];y=u[b+1];}if(a>=0){x-=u[a];y-=u[a+1];}return p->k[e]*(x*p->c[e]+y*p->s[e]);}
static double thrW=0;static int ordc[21];static double blam[MB+12];static int critb,critc;static double soft;
// returns W capacity
static double capac(D*d,double W0,int sym){P p;prep(d,&p,0);double dead[MD+2]={0};
 for(int e=0;e<p.ne;e++){int u=p.dof[p.A[e]],v=p.dof[p.B[e]];if(u>=0)dead[u+1]-=p.w[e]/2;if(v>=0)dead[v+1]-=p.w[e]/2;}
 static char cur[MB+12];memset(cur,1,p.ne);double l0=(W0-12)/8,best=1e9;nF=0;critb=-1;for(int e=0;e<p.ne;e++)blam[e]=1e9;
 if(!ordc[0])for(int i=0;i<21;i++)ordc[i]=(i*8)%21+1;
 for(int oi=0;oi<21;oi++){int cs=ordc[oi];double g[MD],q[MD];memcpy(g,dead,sizeof g);memset(q,0,sizeof q);
  for(int k=0;k<10;k++){int j=cs-k;if(j<1||j>11)continue;int u=p.dof[j]+1;if(k<2)g[u]-=6;else q[u]-=1;}
  double ug[MD],uq[MD];int ok=0,fl;
  for(int it=0;it<25;it++){F*f=0;for(int i=0;i<nF;i++)if(!memcmp(Fs[i].st,cur,p.ne)){f=&Fs[i];break;}
   if(!f){if(nF<24)f=&Fs[nF++];else f=&Fs[23];factor(&p,f,cur);}
   if(!f->ok){f->st[0]=9;return 0;}
   memcpy(ug,g,sizeof g);memcpy(uq,q,sizeof q);solve(&p,f,ug);solve(&p,f,uq);fl=0;
   for(int e=12;e<p.ne;e++)if(p.m[e]==2){double fo=force(&p,e,ug)+l0*force(&p,e,uq);char w=fo>0;if(fabs(fo)>1e-7&&w!=cur[e]){cur[e]=w;fl=1;}}
   if(!fl){ok=1;break;}}
  if(!ok)return 0;
  for(int i=0;i<p.n;i++){double a=ug[i],b=uq[i];if(fabs(a)>.99)return 0;double l=b>0?(.99-a)/b:b<0?(-.99-a)/b:1e9;if(l<best){best=l;critb=-2;critc=cs;}}
  for(int e=0;e<p.ne;e++){if(p.m[e]==2&&!cur[e])continue;double a=force(&p,e,ug),b=force(&p,e,uq);double l=1e9;
   if(b>1e-12)l=(p.lt[e]-a)/b;else if(b<-1e-12&&p.m[e]!=2)l=(-p.lc[e]-a)/b;if(l<.1)l=.1;if(a>p.lt[e]||(p.m[e]!=2&&a<-p.lc[e]))return 0;if(l<blam[e])blam[e]=l;if(l<best){best=l;critb=e;critc=cs;}}
  if(12+8*best<thrW){if(oi){memmove(ordc+1,ordc,oi*sizeof(int));ordc[0]=cs;}return 0;}
 }
 double s=0;for(int e=0;e<p.ne;e++){double r=best/blam[e];r*=r;r*=r;r*=r;r*=r;r*=r;s+=r;}soft=12+8*best*pow(s>1?s:1,-1./32);
 return 12+8*best;}
static double cap2(D*d,double W0){double w=capac(d,W0,0);if(w>0&&fabs(w-W0)>.02*W0){double w2=capac(d,w,0);w=fmin(w2,w*1.1);}return w;}
static int exact(D*d,int verb){P p;prep(d,&p,1);char st[MB+12];for(int i=0;i<p.ne;i++)st[i]=1;F*f=&Fs[0];int dirty=1;
 for(int W=20;W<=2000;W++){double ax[10];ax[0]=ax[1]=6;int ld=W-20;for(int c=1;c<=4;c++){int l=ld/4+((ld%4)>=(5-c)?1:0);ax[2*c]=ax[2*c+1]=(2+l)/2.;}
  for(int cs=0;cs<22;cs++){for(;;){double u[MD];int ok=0;double g[MD]={0};
    for(int e=0;e<p.ne;e++)if(p.alive[e]){int a=p.dof[p.A[e]],v=p.dof[p.B[e]];if(a>=0)g[a+1]-=p.w[e]/2;if(v>=0)g[v+1]-=p.w[e]/2;}
    for(int k=0;k<10;k++){int j=cs-k;if(j<1||j>11)continue;g[p.dof[j]+1]-=ax[k];}
    for(int it=0;it<60;it++){if(dirty){factor(&p,f,st);dirty=0;}if(!f->ok)return W-1;memcpy(u,g,sizeof g);solve(&p,f,u);int fl=0;
     for(int e=0;e<p.ne;e++)if(p.m[e]==2&&p.alive[e]){double fo=force(&p,e,u);char w=fo>0;if(fabs(fo)>(st[e]?1e-7:1e-7)&&w!=st[e]){st[e]=w;fl=1;}}
     if(!fl){ok=1;break;}dirty=1;}
    if(!ok)return W-1;
    for(int i=0;i<p.n;i++)if(fabs(u[i])>1.00001){if(verb)printf("moved W=%d cs=%d\n",W,cs);return W-1==19?0:W-1;}
    double mr=1.00001;int mb=-1;for(int e=0;e<p.ne;e++)if(p.alive[e]&&st[e]){double fo=force(&p,e,u);double r=fo>0?fo/p.lt[e]:(p.m[e]==2?0:-fo/p.lc[e]);if(r>mr+1e-9){mr=r;mb=e;}}
    if(mb<0)break;if(verb)printf("break W=%d cs=%d e=%d (%d-%d m%d)\n",W,cs,mb-12,p.A[mb],p.B[mb],p.m[mb]);
    if(mb<12)return W-1==19?0:W-1;p.alive[mb]=0;st[mb]=0;dirty=1;}}}
 return 2000;}
static int load(D*d,const char*fn){base(d);FILE*f=fopen(fn,"r");if(!f)return 0;int nj,nb;if(fscanf(f,"%d %d",&nj,&nb)!=2)return 0;for(int i=0;i<nj;i++)fscanf(f,"%lf %lf",&d->x[J0+i],&d->y[J0+i]);d->nj=J0+nj;d->nb=nb;
 for(int i=0;i<nb;i++){int a,b,m,n;fscanf(f,"%d %d %d %d",&a,&b,&m,&n);d->a[i]=a;d->b[i]=b;d->m[i]=m;d->n[i]=n;}fclose(f);
 for(int i=J0;i<d->nj;i++){d->mj[i]=-1;for(int j=J0;j<d->nj;j++)if(fabs(48-d->x[i]-d->x[j])<.01&&fabs(d->y[i]-d->y[j])<.01)d->mj[i]=j;}
 for(int i=0;i<nb;i++){d->mb[i]=-1;int a=d->mj[d->a[i]],b=d->mj[d->b[i]];for(int j=0;j<nb;j++)if(d->m[i]==d->m[j]&&d->n[i]==d->n[j]&&((d->a[j]==a&&d->b[j]==b)||(d->a[j]==b&&d->b[j]==a))){d->mb[i]=j;break;}}
 return 1;}
static void save(D*d,const char*fn){char t[300];sprintf(t,"%s.tmp",fn);FILE*f=fopen(t,"w");fprintf(f,"%d %d\n",d->nj-J0,d->nb);for(int i=J0;i<d->nj;i++)fprintf(f,"%.1f %.1f\n",d->x[i],d->y[i]);for(int i=0;i<d->nb;i++)fprintf(f,"%d %d %d %d\n",d->a[i],d->b[i],d->m[i],d->n[i]);fclose(f);rename(t,fn);}
static int sym;
static double r1(double v){return round(v*10)/10;}
static void delb(D*d,int i){ // remove one entry, swap last
 int l=d->nb-1;int mi=d->mb[i];if(mi!=i&&mi>=0)d->mb[mi]=-1;
 if(i!=l){d->a[i]=d->a[l];d->b[i]=d->b[l];d->n[i]=d->n[l];d->m[i]=d->m[l];int ml=d->mb[l];d->mb[i]=ml==l?i:ml;if(ml>=0&&ml!=l)d->mb[ml]=i;}
 d->nb--;}
static void rmb(D*d,int i){int m=sym?d->mb[i]:i;if(m!=i&&m>=0){int h=i>m?i:m,l=i>m?m:i;delb(d,h);delb(d,l);}else delb(d,i);}
static int addb(D*d,int a,int b,int m,int n){if(a==b||(fixedj(a)&&fixedj(b)))return -1;if(d->nb+2>MB)return -1;for(int i=0;i<d->nb;i++)if(d->m[i]==m&&((d->a[i]==a&&d->b[i]==b)||(d->a[i]==b&&d->b[i]==a)))return -1;
 int i=d->nb++;d->a[i]=a;d->b[i]=b;d->m[i]=m;d->n[i]=n;d->mb[i]=i;
 if(sym){int c=d->mj[a],e=d->mj[b];if(!((c==a&&e==b)||(c==b&&e==a))){int j=d->nb++;d->a[j]=c;d->b[j]=e;d->m[j]=m;d->n[j]=n;d->mb[j]=i;d->mb[i]=j;}}return i;}
static int addj(D*d,double x,double y){x=r1(x);y=r1(y);if(d->nj+2>MJ)return -1;int i=d->nj++;d->x[i]=x;d->y[i]=y;d->mj[i]=i;if(sym&&fabs(x-24)>.05){int j=d->nj++;d->x[j]=r1(48-x);d->y[j]=y;d->mj[j]=i;d->mj[i]=j;}return i;}
static void clean(D*d){for(int i=d->nj-1;i>=J0;i--){int c=0;for(int k=0;k<d->nb;k++)c+=d->a[k]==i||d->b[k]==i;if(c)continue;int l=d->nj-1,mi=d->mj[i];if(mi!=i&&mi>=0)d->mj[mi]=-1;
  if(i!=l){d->x[i]=d->x[l];d->y[i]=d->y[l];int ml=d->mj[l];d->mj[i]=ml==l?i:ml;if(ml!=l&&ml>=0)d->mj[ml]=i;for(int k=0;k<d->nb;k++){if(d->a[k]==l)d->a[k]=i;if(d->b[k]==l)d->b[k]=i;}}d->nj--;}}
static int nearj(D*d,int a,double r){for(int t=0;t<40;t++){int b=R(d->nj);if(b!=a&&hypot(d->x[a]-d->x[b],d->y[a]-d->y[b])<r)return b;}return -1;}
static void setn(D*d,int i,int n){d->n[i]=n;if(sym&&d->mb[i]>=0)d->n[d->mb[i]]=n;}
static int chn(D*d,int s){int i=R(d->nb);int n=d->n[i]+s;if(n<1){rmb(d,i);return 1;}if(n>12)return 0;setn(d,i,n);return 1;}
static int mvj(D*d,double step){if(d->nj==J0)return 0;int i=J0+R(d->nj-J0);double dx=step*(U()-.5)*2,dy=step*(U()-.5)*2;if(U()<.3)dx=0;else if(U()<.3)dy=0;double x=r1(d->x[i]+dx),y=r1(d->y[i]+dy);
 if(sym&&d->mj[i]==i)x=24;d->x[i]=x;d->y[i]=y;if(sym&&d->mj[i]!=i){d->x[d->mj[i]]=r1(48-x);d->y[d->mj[i]]=y;}return 1;}
static double ut[MB+12];static int cbm=-1;
static int loose(D*d){int b=R(d->nb);for(int t=0;t<3;t++){int q=R(d->nb);if(ut[q+12]>ut[b+12])b=q;}return b;}
static int move(D*d){double u=U();
 if(cbm>=0&&cbm<d->nb&&U()<.3){int i=cbm;double q=U();
  if(q<.35){int j=loose(d);setn(d,i,d->n[i]+1);if(j==i||j==d->mb[i])return 0;if(d->n[j]>1)setn(d,j,d->n[j]-1);else rmb(d,j);return 1;}
  if(q<.75){int k=U()<.5?d->a[i]:d->b[i];if(k<J0)return 0;double st=U()<.6?.3:1.;double x=r1(d->x[k]+st*(U()*2-1)),y=r1(d->y[k]+st*(U()*2-1));if(sym&&d->mj[k]==k)x=24;d->x[k]=x;d->y[k]=y;if(sym&&d->mj[k]!=k){d->x[d->mj[k]]=r1(48-x);d->y[d->mj[k]]=y;}if(U()<.5)mvj(d,.4);return 1;}
  {int j=loose(d);if(U()<.6){int a=d->a[j],b=d->b[j],m=d->m[j],n=d->n[j];int m2=U()<.5?2:0;if(m2==m)return 0;rmb(d,j);return addb(d,a,b,m2,1+(int)(n*TL[m]/TL[m2]*.7))>=0;}if(d->n[j]>1)setn(d,j,d->n[j]-1);else rmb(d,j);if(U()<.7)mvj(d,.4);return 1;}}
 if(u<.40)return mvj(d,U()<.5?.35:U()<.6?1.2:4);
 if(u<.50)return chn(d,U()<.5?1:-1);
 if(u<.60){return chn(d,1)&&chn(d,-1);}
 if(u<.68){int i=R(d->nb);int a=d->a[i],b=d->b[i],m=d->m[i],n=d->n[i];int m2=R(3);if(m2==m)return 0;double c=n*TL[m]/TL[m2];int n2=(int)(c+U());if(n2<1)n2=1;if(n2>12)return 0;rmb(d,i);return addb(d,a,b,m2,n2)>=0;}
 if(u<.73){rmb(d,R(d->nb));return 1;}
 if(u<.79){int a=R(d->nj),b=nearj(d,a,14);if(b<0)return 0;if(U()<.5)rmb(d,R(d->nb));return addb(d,a,b,R(3),1)>=0;}
 if(u<.88){int i=R(d->nb);int a=d->a[i],b=d->b[i],m=d->m[i],n=d->n[i];if(U()<.5){int t=a;a=b;b=t;}int c=nearj(d,b,7);if(c<0||c==a)return 0;rmb(d,i);return addb(d,a,c,m,n)>=0;}
 if(u<.93){int i=R(d->nb);int a=d->a[i],b=d->b[i],m=d->m[i],n=d->n[i];double L=len(d,i);if(L<2)return 0;double t=.3+.4*U();int j=addj(d,d->x[a]+t*(d->x[b]-d->x[a])+U()*2-1,d->y[a]+t*(d->y[b]-d->y[a])+U()*2-1);if(j<0)return 0;rmb(d,i);if(addb(d,a,j,m,n)<0||addb(d,j,b,m,n)<0)return 0;int c=nearj(d,j,9);if(c<0||c==a||c==b)return 0;return addb(d,j,c,R(3),1)>=0;}
 if(u<.97){if(d->nj==J0)return 0;int i=J0+R(d->nj-J0);int c=nearj(d,i,7);if(c<0)return 0;int A[MB],Bn[MB],M[MB],N[MB],k=0; // merge i into c
  for(int q=d->nb-1;q>=0;q--){if(q>=d->nb)continue;if(d->a[q]==i||d->b[q]==i){int o=d->a[q]==i?d->b[q]:d->a[q];A[k]=o;M[k]=d->m[q];N[k]=d->n[q];k++;rmb(d,q);}}
  for(int q=0;q<k;q++)if(A[q]!=c&&A[q]!=i)addb(d,A[q],c,M[q],N[q]);return 1;}
 {int a=R(13);if(fixedj(a))return 0;double y=U()*16-8;int j=addj(d,d->x[a]+U()*6-3,y);if(j<0)return 0;int n=0;for(int t=0;t<3;t++){int c=t?nearj(d,j,9):a;if(c>=0&&addb(d,j,c,R(3),1)>=0)n++;}return n>1;}
}
static double fb(double c){return c>BUD?pow(BUD/c,3):pow(BUD/c,.25);}
int main(int c,char**v){D d;if(!strcmp(v[1],"-x")){sym=0;load(&d,v[2]);double W=capac(&d,300,0);W=cap2(&d,W>0?W:100);printf("valid %d cost %.3f cap %.2f crit %d case %d soft %.1f exact %d\n",valid(&d),cost(&d),W,critb-12,critc,soft,exact(&d,1));return 0;}
 S=atoi(v[3])*7919ULL+12345;for(int i=0;i<20;i++)rn();double T=atof(v[4]);sym=atoi(v[5]);double Ta=atof(v[6]),Tb=atof(v[7]);
 load(&d,v[1]);if(sym)for(int i=0;i<d.nb;i++)if(d.mb[i]<0||d.mj[d.a[i]]<0){printf("nosym %d\n",i);return 1;}
 double W=cap2(&d,100);if(W>0)W=cap2(&d,W);double E=W>0?(.6*W+.4*soft)*fb(cost(&d)):0,ws=.4,So=soft,best=0;printf("start valid %d W %.1f cost %.1f\n",valid(&d),W,cost(&d));fflush(stdout);
 double t0=now(),Te=Ta;long it=0,ac=0;D n,bd=d;double tp=0;
 for(;;it++){if((it&63)==0){double t=now()-t0;if(t>T)break;ws=.4*(1-t/T)+.03;E=((1-ws)*W+ws*So)*fb(cost(&d));Te=Ta*pow(Tb/Ta,t/T);if(t>tp){tp+=T/8;printf("%.0fs it %ld ac %ld W %.1f c %.1f best %.2f nj %d nb %d\n",t,it,ac,W,cost(&d),best,d.nj-J0,d.nb);fflush(stdout);}}
  n=d;if(!move(&n)||n.nb<1)continue;if(U()<.12&&!move(&n))continue;if(n.nb<1)continue;clean(&n);if(!valid(&n))continue;double co=cost(&n);if(co>BUD*1.06)continue;
  double eth=E+Te*log(U()+1e-300);thrW=eth/fb(co);n.nb=n.nb;double w=cap2(&n,W>30?W:100);thrW=0;if(w<=0)continue;double e=((1-ws)*w+ws*soft)*fb(co);
  if(e>=eth){d=n;E=e;W=w;So=soft;cbm=critb-12;memcpy(ut,blam,sizeof ut);ac++;if(w>best&&co<=BUD){best=w;bd=d;save(&bd,v[2]);}}}
 int ex=exact(&bd,0);printf("END %s best %.2f cost %.2f exact %d it %ld\n",v[2],best,cost(&bd),ex,it);return 0;}
