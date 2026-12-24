#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <time.h>
#define W 40
#define MAXP 72
#define ID(x,y,z) ((z)*576+(y)*24+(x))
typedef unsigned short u16; typedef unsigned u32;
typedef struct{u16*c;int n[W+1];int off[W+2];}Siege; 
// shot: header kind,len, cells
typedef struct{u16*buf;int start[W+2];}Sg;
static __thread unsigned long long rs;
static double U(){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return (rs*2685821657736338717ULL>>11)/9007199254740992.0;}
static double G(){return sqrt(-2*log(1-U()))*cos(6.283185307179586*U());}
static int iscore(int x,int y,int z){return x>=11&&x<=12&&y>=11&&y<=12&&z<2;}
static int cmpd(const void*a,const void*b){double x=*(double*)a,y=*(double*)b;return x<y?-1:x>y;}
static void edge(double*x,double*y){int e=U()*4;double t=.5+U()*23;if(e==0)*x=0,*y=t;else if(e==1)*x=24,*y=t;else if(e==2)*x=t,*y=0;else *x=t,*y=24;}
static int path(double x0,double y0,double dx,double dy,double z0,double b,double c,double end,u16*o){
 double t[200];int n=0;t[n++]=0;t[n++]=end;
 for(int k=0;k<=24;k++){if(dx){double q=(k-x0)/dx;if(q>0&&q<end)t[n++]=q;}if(dy){double q=(k-y0)/dy;if(q>0&&q<end)t[n++]=q;}}
 if(b||c)for(int k=1;k<=10;k++){double D=b*b-4*c*(z0-k);if(D>0){D=sqrt(D);double q=(-b+D)/(2*c);if(q>0&&q<end)t[n++]=q;q=(-b-D)/(2*c);if(q>0&&q<end)t[n++]=q;}}
 qsort(t,n,8,cmpd);int m=0;
 for(int i=0;i+1<n;i++){if(t[i+1]-t[i]<1e-12)continue;double s=(t[i]+t[i+1])/2;int x=floor(x0+dx*s),y=floor(y0+dy*s),z=floor(z0+b*s+c*s*s);
  if(x<0||y<0||x>23||y>23||z<0||z>9)continue; if(iscore(x,y,z)){o[m++]=6000;break;} o[m++]=ID(x,y,z);}
 return m;}
static u16*gen(unsigned long long seed,int*start){ // full siege
 rs=seed*0x9E3779B97F4A7C15ULL+12345;for(int i=0;i<10;i++)U();
 u16*b=malloc(2*80*1700);int p=0;
 for(int w=1;w<=W;w++){start[w]=p;int nb=4+w,nf=w%2?0:w;int B=nb,F=nf;
  while(B+F){int f=U()*(B+F)>=B;if(f)F--;else B--;double x,y;edge(&x,&y);double m=3+6*U(),sd=f?2.4:1.6;double tx=12+sd*G(),ty=12+sd*G();
   double bb=4*m-2.5,c=3-4*m;double end=(-bb-sqrt(bb*bb-4*c*.5))/(2*c);
   int n=path(x,y,tx-x,ty-y,.5,bb,c,end,b+p+2);b[p]=f;b[p+1]=n;p+=2+n;}
  if(w%3==0)for(int r=0;r<2;r++){double x,y;edge(&x,&y);double tx=11.1+1.8*U(),ty=11.1+1.8*U();int n=path(x,y,tx-x,ty-y,.5,0,0,1,b+p+2);b[p]=2;b[p+1]=n;p+=2+n;}
 }start[W+1]=p;return realloc(b,2*p);}
typedef struct{int n;u16 c[5760];char t[5760];}Des;
static const int cost[4]={0,1,3,14},str[4]={0,30,80,240};
typedef struct{u32 B[10][26];u32 S[10][3][26];int hp[5761];char ty[5760];int minz;}St;
#define M24 0xffffffu
static int supp(St*s,int z0,int apply){int bad=0;
 for(int z=z0;z<10;z++){int ch=0;
  static u32 all[26];
  u32 (*N)[26]=s->S[z],T[3][26];memset(T,0,sizeof T);
  for(int y=1;y<=24;y++){u32 b=s->B[z][y];u32 g=z==0?M24:0;if(z==2&&(y==12||y==13))g=3u<<11;
   u32 p0=z?s->S[z-1][0][y]:0;T[0][y]=b&(g|p0);}
  for(int y=1;y<=24;y++){u32 b=s->B[z][y];if(!b)continue;u32 a=T[0][y];T[1][y]=b&(a|(z?s->S[z-1][1][y]:0)|a<<1|a>>1|T[0][y-1]|T[0][y+1]);}
  for(int y=1;y<=24;y++){u32 b=s->B[z][y];if(!b)continue;u32 a=T[1][y];T[2][y]=b&(a|(z?s->S[z-1][2][y]:0)|a<<1|a>>1|T[1][y-1]|T[1][y+1]);
   u32 k=b&~T[2][y];if(k){bad=1;if(apply){s->B[z][y]&=~k;while(k){int x=__builtin_ctz(k);k&=k-1;s->hp[ID(x,y-1,z)]=0;}}}}
  if(memcmp(T,N,sizeof T)){memcpy(N,T,sizeof T);ch=1;}
  if(!ch&&z>z0&&0)break;
  if(!ch&&z>=z0)break; // layers above unaffected if own B unchanged
 }return bad;}
static void kill1(St*s,int c){s->hp[c]=0;s->B[c/576][c/24%24+1]&=~(1u<<(c%24));}
static void place(St*s,int c,int t){s->hp[c]=str[t];s->ty[c]=t;s->B[c/576][c/24%24+1]|=1u<<(c%24);}
static int total(Des*d){int t=0;for(int i=0;i<d->n;i++)t+=cost[(int)d->t[i]];return t;}
static void init(Des*d,St*s){memset(s,0,sizeof*s);for(int i=0;i<d->n;i++)place(s,d->c[i],d->t[i]);
 // full support
 for(int z=0;z<10;z++)supp(s,z,1);}
static int DBG;static long dw[W+2][3];static double dm[W+2];
static double run(Des*d,St*base,u16*b,int*start,int money){St s=*base;double core=100;
 for(int w=1;w<=W;w++){int p=start[w],e=start[w+1];int broke=0;
  while(p<e){int k=b[p],n=b[p+1];u16*c=b+p+2;p+=2+n;
   if(k==1){for(int i=0;i<n;i++){if(c[i]==6000)break;if(s.hp[c[i]]){if(s.ty[c[i]]==1){
       int q[16],h=0,t=0;q[t++]=c[i];kill1(&s,c[i]);int mz=9;
       while(h<t){int a=q[h++],x=a%24,y=a/24%24,z=a/576;if(z<mz)mz=z;
        static const int D[6][3]={{0,0,1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,-1}};
        for(int j=0;j<6&&t<8;j++){int X=x+D[j][0],Y=y+D[j][1],Z=z+D[j][2];if(X<0||Y<0||Z<0||X>23||Y>23||Z>9)continue;int g=ID(X,Y,Z);if(s.hp[g]&&s.ty[g]==1){kill1(&s,g);q[t++]=g;}}}
       int mx=mz;for(int j=0;j<t;j++)if(q[j]/576>mx)mx=q[j]/576;
       for(int z=mz;z<=mx;z++)supp(&s,z,1);broke=1;}break;}}}
   else{int D=k==0?60+6*w:200+20*w;for(int i=0;i<n;i++){int g=c[i];if(g==6000){core-=D;if(core<=0){if(DBG){dw[w][k==2]++;dw[w][2]+=money;}return w-1;}break;}
      int h=s.hp[g];if(!h)continue;if(h>D){s.hp[g]=h-D;break;}
      D-=h;kill1(&s,g);supp(&s,g/576,1);broke=1;if(D<=0)break;}}
  }
  if(broke&&money>0){int zz[10]={0},any=0;for(int i=0;i<d->n;i++){int c=d->c[i];if(!s.hp[c]){int k=cost[(int)d->t[i]];if(k>money)continue;
     if(c>=576&&!s.hp[c-576]){int x=c%24,y=c/24%24,z=c/576;if(!(z==2&&x>=11&&x<=12&&y>=11&&y<=12))continue;}
     money-=k;place(&s,c,d->t[i]);zz[c/576]=1;any=1;}}
   if(any)for(int z=0;z<10;z++)if(zz[z])supp(&s,z,1);}
 }return W;}
/* ---- search ---- */
typedef struct{int n;u16 c[1500];char t[1500];}Orb; 
static int NS,SYM,NT;static u16**SB;static int(*SS)[W+2];
static int images(int c,int*o){int x=c%24,y=c/24%24,z=c/576,m=0;int P[8][2]={{x,y},{23-x,23-y},{23-y,x},{y,23-x},{y,x},{23-y,23-x},{23-x,y},{x,23-y}};
 for(int i=0;i<SYM;i++){int g=ID(P[i][0],P[i][1],z),k=0;for(;k<m;k++)if(o[k]==g)break;if(k==m)o[m++]=g;}return m;}
static int allowed(int c){int x=c%24,y=c/24%24,z=c/576;if(iscore(x,y,z))return 0;return !(z==0&&x>=9&&x<=14&&y>=9&&y<=14);}
static void expand(Orb*o,Des*d){d->n=0;for(int i=0;i<o->n;i++){int im[8],m=images(o->c[i],im);for(int j=0;j<m;j++){d->c[d->n]=im[j];d->t[d->n++]=o->t[i];}}}
static void compress(Des*d,Orb*o){static __thread char seen[5760];memset(seen,0,5760);o->n=0;for(int i=0;i<d->n;i++){if(seen[d->c[i]])continue;int im[8],m=images(d->c[i],im);for(int j=0;j<m;j++)seen[im[j]]=1;o->c[o->n]=d->c[i];o->t[o->n++]=d->t[i];}}
static int find(Orb*o,int c){int im[8],m=images(c,im);for(int i=0;i<o->n;i++)for(int j=0;j<m;j++)if(o->c[i]==im[j])return i;return -1;}
static void del(Orb*o,int i){memmove(o->c+i,o->c+i+1,2*(o->n-i-1));memmove(o->t+i,o->t+i+1,o->n-i-1);o->n--;}
static void ins(Orb*o,int i,int c,int t){memmove(o->c+i+1,o->c+i,2*(o->n-i));memmove(o->t+i+1,o->t+i,o->n-i);o->c[i]=c;o->t[i]=t;o->n++;}
static int rnd(int n){return U()*n;}
static int rtype(){double u=U();return u<.42?1:u<.8?2:3;}
static void mutate(Orb*o){int k=1+(U()<.4)+(U()<.2);while(k--){double u=U();
 if(u<.2&&o->n)o->t[rnd(o->n)]=rtype();
 else if(u<.4&&o->n)del(o,rnd(o->n));
 else if(u<.7){int c;if(U()<.6&&o->n){int a=o->c[rnd(o->n)],x=a%24,y=a/24%24,z=a/576;int r=rnd(7);if(r<2)z++;else if(r==2)z--;else if(r==3)x++;else if(r==4)x--;else if(r==5)y++;else y--;if(x<0||y<0||z<0||x>23||y>23||z>9)continue;c=ID(x,y,z);}
   else {c=ID(6+rnd(12),6+rnd(12),rnd(U()<.5?3:10));if(U()<.2)c=ID(rnd(24),rnd(24),0);}
   if(!allowed(c))continue;int i=find(o,c);if(i>=0)o->t[i]=rtype();else ins(o,U()<.3?o->n:rnd(o->n+1),c,rtype());}
 else if(u<.85&&o->n>1){int i=rnd(o->n),c=o->c[i],t=o->t[i];del(o,i);ins(o,rnd(o->n+1),c,t);}
 else if(u<.93&&o->n>1){int i=rnd(o->n),j=rnd(o->n);char t=o->t[i];o->t[i]=o->t[j];o->t[j]=t;}
 else if(o->n>1){ // shift a block
   int i=rnd(o->n),a=o->c[i];int r=rnd(6);int dd[6]={1,-1,24,-24,576,-576};int c=a+dd[r];if(c<0||c>=5760||!allowed(c))continue;if(find(o,c)>=0)continue;o->c[i]=c;}
 }}
static double evalD(Des*d,double*per,double*cur,double thr,int*done){int m=1000-total(d);*done=0;if(m<0)return -1;St s;init(d,&s);
 for(int i=0;i<d->n;i++)if(!s.hp[d->c[i]])return -1;
 double sum=0,df=0,d2=0;for(int i=0;i<NS;i++){per[i]=run(d,&s,SB[i],SS[i],m);sum+=per[i];
  if(cur){double q=per[i]-cur[i];df+=q;d2+=q*q;if((i&31)==31&&i+1<NS){double n=i+1,mu=df/n,se=sqrt((d2/n-mu*mu)/n+1e-4);if(mu+2.2*se<thr)return -1;}}}
 *done=1;return sum/NS;}
static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;static Orb GB;static double gb=-1;static double TL,T0;static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}static double t00;static long evs;
static Des ID0;static unsigned SEED;static char*OUT;
static void save(Orb*o){Des d;expand(o,&d);FILE*f=fopen(OUT,"w");fprintf(f,"{\"blocks\": [");const char*nm[]={"","wood","stone","iron"};for(int i=0;i<d.n;i++)fprintf(f,"%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",i?", ":"",d.c[i]%24,d.c[i]/24%24,d.c[i]/576,nm[(int)d.t[i]]);fprintf(f,"]}\n");fclose(f);}
static void*th(void*a){long id=(long)a;rs=(SEED*1000+id+1)*0x9E3779B97F4A7C15ULL;for(int i=0;i<10;i++)U();
 Orb cur;pthread_mutex_lock(&mu);cur=GB;pthread_mutex_unlock(&mu);Des d;double*pc=malloc(8*NS),*pn=malloc(8*NS);int dn;expand(&cur,&d);double cs=evalD(&d,pc,0,0,&dn);
 pthread_mutex_lock(&mu);if(cs>gb)gb=cs;pthread_mutex_unlock(&mu);double lastsync=now();long n=0;
 while(1){double t=(now()-t00)/TL;if(t>1)break;double T=T0*(1-t)*(1-t)+1e-4;
  Orb o=cur;mutate(&o);expand(&o,&d);double thr=T*log(U()+1e-12);double v=evalD(&d,pn,pc,thr,&dn);n++;
  if(dn&&v-cs>=thr){cur=o;cs=v;double*q=pc;pc=pn;pn=q;
   if(v>gb){pthread_mutex_lock(&mu);if(v>gb){gb=v;GB=o;save(&o);}pthread_mutex_unlock(&mu);}}
  if(now()-lastsync>TL/12){lastsync=now();if(cs<gb-1.5*T){pthread_mutex_lock(&mu);cur=GB;pthread_mutex_unlock(&mu);expand(&cur,&d);cs=evalD(&d,pc,0,0,&dn);}
   if(id==0)printf("t=%.2f T=%.3f cur=%.3f best=%.3f n=%ld\n",t,T,cs,gb,n),fflush(stdout);}
 }return 0;}
int main(int ac,char**av){ // mode in out ns sym time T seed
 FILE*f=fopen(av[2],"r");int x,y,z,t;while(fscanf(f,"%d %d %d %d",&x,&y,&z,&t)==4){ID0.c[ID0.n]=ID(x,y,z);ID0.t[ID0.n++]=t;}
 OUT=av[3];NS=atoi(av[4]);SYM=atoi(av[5]);TL=atof(av[6]);T0=atof(av[7]);SEED=atoi(av[8]);NT=atoi(av[9]);
 SB=malloc(8*NS);SS=malloc(NS*sizeof*SS);for(int i=0;i<NS;i++)SB[i]=gen(SEED*100000ull+i+1,SS[i]);
 t00=now();
 if(av[1][0]=='e'){DBG=1;double*p=malloc(8*NS);int dn;double v=evalD(&ID0,p,0,0,&dn),s2=0;for(int i=0;i<NS;i++)s2+=(p[i]-v)*(p[i]-v);printf("%.3f se %.3f cost %d  %.1fus/siege\n",v,sqrt(s2/NS/NS),total(&ID0),(now()-t00)/NS*1e6);if(ac>10)for(int w=1;w<=W;w++)if(dw[w][0]+dw[w][1])printf("wave %d boulder %ld ram %ld money %ld\n",w,dw[w][0],dw[w][1],dw[w][2]/(dw[w][0]+dw[w][1]));return 0;}
 compress(&ID0,&GB);pthread_t h[64];for(long i=0;i<NT;i++)pthread_create(h+i,0,th,(void*)i);for(int i=0;i<NT;i++)pthread_join(h[i],0);
 printf("final %.3f\n",gb);}
