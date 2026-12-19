#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#define W 41
typedef uint64_t u64;
static u64 S;static double U(){S^=S<<13;S^=S>>7;S^=S<<17;return (S>>11)*(1.0/9007199254740992.0);}
static double G(){return sqrt(-2*log(1-U()))*cos(2*M_PI*U());}
typedef struct{int off;short len;char kind;}Shot;
static short *P;static int np=0,cp=0;
static int R;static int MAXW=32;
static Shot *SH;static int *WS; static int ns=0,cs=0;
#define ID(x,y,z) (((z)*24+(y))*24+(x))
static int cmp(const void*a,const void*b){double d=*(double*)a-*(double*)b;return d<0?-1:d>0;}
static void edge(double*x,double*y){int e=U()*4;double p=.5+23*U();if(e==0){*x=0;*y=p;}else if(e==1){*x=24;*y=p;}else if(e==2){*x=p;*y=0;}else{*x=p;*y=24;}}
static void mk(int kind){
 double x,y,tx,ty,b=0,c=0,T;edge(&x,&y);
 if(kind==2){tx=11.1+1.8*U();ty=11.1+1.8*U();T=1;}
 else{double s=kind?2.4:1.6;tx=12+s*G();ty=12+s*G();double h=3+6*U();
  b=4*h-2.5;c=.5-b; T=(-b-sqrt(b*b-4*c*.5))/(2*c);}
 double t[200];int n=0;t[n++]=0;t[n++]=T;
 for(int i=0;i<=24;i++){double q=(i-x)/(tx-x);if(q>0&&q<T)t[n++]=q;q=(i-y)/(ty-y);if(q>0&&q<T)t[n++]=q;}
 if(kind!=2)for(int i=0;i<=10;i++){double D=b*b-4*c*(.5-i);if(D<0)continue;D=sqrt(D);double q=(-b-D)/(2*c);if(q>0&&q<T)t[n++]=q;q=(-b+D)/(2*c);if(q>0&&q<T)t[n++]=q;}
 qsort(t,n,8,cmp);
 if(ns==cs){cs=cs*2+1000;SH=realloc(SH,cs*sizeof(Shot));}
 if(np+200>cp){cp=cp*2+10000;P=realloc(P,cp*2L);}
 Shot*s=&SH[ns++];s->off=np;s->kind=kind;
 for(int i=0;i+1<n;i++){if(t[i+1]-t[i]<1e-12)continue;double m=(t[i]+t[i+1])/2;int X=floor(x+(tx-x)*m),Y=floor(y+(ty-y)*m),Z=kind==2?0:floor(.5+b*m+c*m*m);
  if(X<4||X>19||Y<4||Y>19||Z<0||Z>9)continue;P[np++]=ID(X,Y,Z);}
 s->len=np-s->off;}
static void gen(int r,u64 seed){S=seed*0x9E3779B97F4A7C15ull+77;R=r;WS=malloc(sizeof(int)*(r*W+1));
 for(int i=0;i<20;i++)U();
 for(int i=0;i<r;i++)for(int n=1;n<=W;n++){WS[i*W+n-1]=ns;if(n>MAXW)continue;int a=4+n,f=n%2?0:n;
  while(a+f){if(U()*(a+f)<a){mk(0);a--;}else{mk(1);f--;}}
  if(n%3==0){mk(2);mk(2);}}
 WS[r*W]=ns;}
static const int C[4]={0,1,3,14},H[4]={0,30,80,240};
typedef struct{short c;char t;}B;
typedef struct{uint32_t o[10][24],s[10][3][24];short hp[5760];char ty[5760];}F;
#define CORE 9
// recompute support from layer z0; layers up to z1 may have been changed
static int sup(F*f,int z0,int z1){int dr=0;
 for(int z=z0;z<10;z++){uint32_t a0[24]={0},a1[24]={0},a2[24]={0};uint32_t*o=f->o[z];uint32_t ch=0;
  for(int y=4;y<20;y++)a0[y]=o[y]&(z==0?~0u:f->s[z-1][0][y]|((z==2&&(y==11||y==12))?3u<<11:0));
  for(int y=4;y<20;y++)a1[y]=o[y]&(a0[y]|a0[y]<<1|a0[y]>>1|a0[y-1]|a0[y+1]|(z?f->s[z-1][1][y]:0));
  for(int y=4;y<20;y++)a2[y]=o[y]&(a1[y]|a1[y]<<1|a1[y]>>1|a1[y-1]|a1[y+1]|(z?f->s[z-1][2][y]:0));
  for(int y=4;y<20;y++){uint32_t d=o[y]&~a2[y];while(d){int x=__builtin_ctz(d);d&=d-1;f->ty[ID(x,y,z)]=0;dr++;}
   o[y]=a2[y];ch|=(a0[y]^f->s[z][0][y])|(a1[y]^f->s[z][1][y])|(a2[y]^f->s[z][2][y]);
   f->s[z][0][y]=a0[y];f->s[z][1][y]=a1[y];f->s[z][2][y]=a2[y];}
  if(!ch&&z>=z1)break;}
 return dr;}
static void rem(F*f,int c){f->ty[c]=0;f->o[c/576][c/24%24]&=~(1u<<(c%24));}
static void put(F*f,int c,int t){f->ty[c]=t;f->hp[c]=H[t];f->o[c/576][c/24%24]|=1u<<(c%24);}
static F F0;
static int setup(B*b,int n){memset(&F0,0,sizeof F0);int m=0;for(int z=0;z<2;z++)for(int x=11;x<13;x++)for(int y=11;y<13;y++)F0.ty[ID(x,y,z)]=CORE;
 for(int i=0;i<n;i++){if(F0.ty[b[i].c])return -1;put(&F0,b[i].c,b[i].t);m+=C[b[i].t];}
 if(m>1000)return -1;if(sup(&F0,0,9))return -1;return 1000-m;}
static int RK[3];static int ASY=0;
static double sieg(B*b,int n,int money,int r,int*full,int*left){F f;memcpy(&f,&F0,sizeof f);double core=100;
 for(int w=1;w<=MAXW;w++){int a=WS[r*W+w-1],e=WS[r*W+w];
  for(int i=a;i<e;i++){Shot*s=&SH[i];short*p=P+s->off;int l=s->len;
   if(s->kind==1){for(int j=0;j<l;j++){int t=f.ty[p[j]];if(!t)continue;if(t!=1)break;
      int q[8],h=0,k=1;q[0]=p[j];rem(&f,q[0]);
      while(h<k&&k<8){int c=q[h++];static const int d[6]={576,1,-1,24,-24,-576};for(int u=0;u<6&&k<8;u++){int v=c+d[u];if(v<0||v>=5760)continue;if(f.ty[v]==1){q[k++]=v;rem(&f,v);}}}
      sup(&f,0,9);break;}continue;}
   int D=s->kind==2?200+20*w:60+6*w;
   for(int j=0;j<l&&D>0;j++){int c=p[j],t=f.ty[c];if(!t)continue;if(t==CORE){core-=D;break;}
    if(f.hp[c]>D){f.hp[c]-=D;break;}D-=f.hp[c];rem(&f,c);sup(&f,c/576,c/576);}
   if(core<=0){RK[(int)s->kind]++;*full=w-1;*left=money;return w-1+.5*(i-a)/(double)(e-a);}
  }
  int any=0;
  for(int i=0;i<n;i++){int c=b[i].c,t=b[i].t;if(f.ty[c]||C[t]>money)continue;if(c>=576&&!f.ty[c-576])continue;put(&f,c,t);money-=C[t];any=1;}
  if(any)sup(&f,0,9);
 }
 *full=MAXW;*left=money;return MAXW;}
static double SC,LF;
static double eval(B*b,int n,int lo,int hi){int m=setup(b,n);if(m<0)return -1;double s=0;SC=LF=0;for(int r=lo;r<hi;r++){int f,l;s+=sieg(b,n,m,r,&f,&l);SC+=f;LF+=l;}SC/=hi-lo;LF/=hi-lo;return s/(hi-lo);}
typedef struct{signed char a,b,z,t;}O;
static int expand(O*o,int n,B*b){if(ASY){for(int i=0;i<n;i++){b[i].c=ID(12+o[i].a,12+o[i].b,o[i].z);b[i].t=o[i].t;}return n;}int k=0;for(int i=0;i<n;i++){int A=o[i].a,Bb=o[i].b;for(int s=0;s<(A==Bb?1:2);s++){int p=s?Bb:A,q=s?A:Bb;for(int m=0;m<4;m++){if(k>=1000)return 1001;b[k].c=ID(m&1?12+p:11-p,m&2?12+q:11-q,o[i].z);b[k++].t=o[i].t;}}}return k;}
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static void dump(O*o,int n,const char*fn){FILE*f=fopen(fn,"w");for(int i=0;i<n;i++)fprintf(f,"%d %d %d %d\n",o[i].a,o[i].b,o[i].z,o[i].t);fclose(f);}
static void js(B*b,int n,const char*fn){const char*T[]={"","wood","stone","iron"};FILE*f=fopen(fn,"w");fprintf(f,"{\"blocks\": [");for(int i=0;i<n;i++)fprintf(f,"%s{\"x\":%d,\"y\":%d,\"z\":%d,\"type\":\"%s\"}",i?",\n":"",b[i].c%24,b[i].c/24%24,b[i].c/576,T[(int)b[i].t]);fprintf(f,"]}\n");fclose(f);}
int main(int c,char**v){ // sa seed secs out [in T0] | ev file json show  ASY=getenv("ASY")!=0;
 ASY=getenv("ASY")!=0; O o[400];int n=0;B b[1100];
 if(!strcmp(v[1],"ev")){gen(3000,999);FILE*f=fopen(v[2],"r");int A,Bq,z,t;while(fscanf(f,"%d %d %d %d",&A,&Bq,&z,&t)==4)o[n++]=(O){A,Bq,z,t};
  int k=expand(o,n,b);double s=eval(b,k,0,3000);printf("%s soft %.3f score %.3f left %.0f start money %d blocks %d killers b%d r%d\n",v[2],s,SC,LF,setup(b,k),k,RK[0],RK[2]);if(c>3)js(b,k,v[3]);
  if(c>4)for(int B_=0;B_<7;B_++){for(int z=0;z<9;z++){for(int a=0;a<7;a++){int t=F0.ty[ID(12+a,12+B_,z)];putchar(t==9?'C':".wsi"[t]);}putchar(' ');}puts("");}
  return 0;}
 int seed=atoi(v[2]);double secs=atof(v[3]);int RR=700;gen(RR,seed+1000);S=seed*7919+13;
 if(c>5){FILE*f=fopen(v[5],"r");int A,Bq,z,t;while(fscanf(f,"%d %d %d %d",&A,&Bq,&z,&t)==4)o[n++]=(O){A,Bq,z,t};}
 else{int rad=1+seed%3,ht=3+seed/3%3,t=1+(seed/2)%2;for(int z=0;z<ht;z++)for(int a=0;a<=rad;a++)for(int q=0;q<=a;q++){if(a==0&&z<2)continue;o[n++]=(O){a,q,z,t};}}
 int k0=expand(o,n,b);double c60=eval(b,k0,0,60);
 double cur=eval(b,k0,0,RR),best=cur;double t0=now();int it=0;double T0=c>6?atof(v[6]):.12;printf("start %.3f\n",cur);
 while(1){double el=(now()-t0)/secs;if(el>=1)break;it++;double T=T0*(1-el)+.004;
  O p[400];int m=n;memcpy(p,o,sizeof o);int mv=1+(U()<.4)+(U()<.2);
  for(int q=0;q<mv;q++){double u=U();int i=m?(int)(U()*m):0;
   if(u<.22&&m){p[i].t=1+(int)(U()*3);}
   else if(u<.42&&m){memmove(p+i,p+i+1,(m-i-1)*sizeof(O));m--;}
   else if(u<.72&&m<390){O x;if(U()<.8&&m){x=p[i];int d=U()*5;if(d<2)x.z++;else if(d==2)x.a++;else if(d==3)x.b++;else if(U()<.5)x.z--;else x.a--;}else x=(O){U()*5,U()*5,U()*7,0};
     if(!ASY&&x.b>x.a){int t=x.a;x.a=x.b;x.b=t;}if(ASY){if(U()<.3){x=p[i];if(U()<.5)x.b--;else x.z++;}if(x.a<-7||x.b<-7||x.a>6||x.b>6||x.z<0||x.z>8)continue;}else if(x.b<0||x.a>6||x.z<0||x.z>8||(x.a==0&&x.z<2))continue;int dup=0;for(int j=0;j<m;j++)if(p[j].a==x.a&&p[j].b==x.b&&p[j].z==x.z)dup=1;if(dup)continue;
     x.t=U()<.5&&m?p[i].t:1+(int)(U()*3);int k=U()<.5?i+1:(int)(U()*(m+1));if(k>m)k=m;memmove(p+k+1,p+k,(m-k)*sizeof(O));p[k]=x;m++;}
   else if(u<.9&&m){O x=p[i];memmove(p+i,p+i+1,(m-i-1)*sizeof(O));int k=U()*m;memmove(p+k+1,p+k,(m-1-k)*sizeof(O));p[k]=x;}
   else if(m){int j=U()*m;int t=p[i].t;p[i].t=p[j].t;p[j].t=t;}
  }
  int k=expand(p,m,b);if(k>1000)continue;double thr=cur+T*log(U());
  double e=eval(b,k,0,60);if(e<0)continue;double s1=e;
  if(s1<c60-.5)continue;
  e=(e*60+eval(b,k,60,RR)*(RR-60))/RR;
  if(e>=thr){cur=e;c60=s1;n=m;memcpy(o,p,sizeof o);if(cur>best){best=cur;dump(o,n,v[4]);}}
 }
 printf("seed %d best %.3f iters %d\n",seed,best,it);}
