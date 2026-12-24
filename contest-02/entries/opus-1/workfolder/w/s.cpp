#include <iostream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <random>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string>
#include <chrono>
#include <iterator>
#include <thread>
#include <mutex>
using namespace std; typedef unsigned long long U; typedef uint16_t u16;
// area 16x16 offset 4 ; idx = z*256+y*16+x
const int CORE=60000; int ST[4]={0,30,80,240},CO[4]={0,1,3,14};
struct Shot{int kind;int b,e;};// 0 boulder 1 fire 2 ram
struct Siege{vector<Shot> s;vector<int> we;vector<u16> c;};
int MW=30;
struct B{u16 c;uint8_t t;};typedef vector<B> F;
bool isCore(int x,int y,int z){return x>=11&&x<=12&&y>=11&&y<=12&&z<=1;}
void trace(Siege&S,int kind,double sx,double sy,double tx,double ty,double h){
 double T[200];int n=0;double c=0,b=0,te=1;
 if(kind<2){c=2*(0.5+1)-4*h;b=0.5-c;te=(-b-sqrt(b*b-2*c))/(2*c);} // z=.5+b t+c t^2
 double dx=tx-sx,dy=ty-sy;
 for(int k=0;k<=24;k++){if(dx){double t=(k-sx)/dx;if(t>0&&t<te)T[n++]=t;}if(dy){double t=(k-sy)/dy;if(t>0&&t<te)T[n++]=t;}}
 if(kind<2)for(int k=1;k<=10;k++){double d=b*b-4*c*(0.5-k);if(d>0){d=sqrt(d);for(double t:{(-b+d)/(2*c),(-b-d)/(2*c)})if(t>0&&t<te)T[n++]=t;}}
 T[n++]=0;T[n++]=te;sort(T,T+n);Shot s;s.kind=kind;s.b=S.c.size();
 for(int i=0;i+1<n;i++){if(T[i+1]-T[i]<1e-12)continue;double t=(T[i]+T[i+1])/2;int x=floor(sx+dx*t),y=floor(sy+dy*t),z=kind<2?(int)floor(.5+b*t+c*t*t):0;
  if(x<0||y<0||x>23||y>23||z<0||z>9)continue;if(isCore(x,y,z)){S.c.push_back(CORE);break;}
  if(x<4||y<4||x>19||y>19)continue;S.c.push_back(z*256+(y-4)*16+x-4);}
 s.e=S.c.size();S.s.push_back(s);}
Siege gen(U seed){mt19937_64 r(seed);uniform_real_distribution<double>u(0,1);normal_distribution<double>g(0,1);Siege S;
 auto edge=[&](double&x,double&y){int e=r()%4;double p=.5+23*u(r);if(e==0)x=0,y=p;if(e==1)x=24,y=p;if(e==2)x=p,y=0;if(e==3)x=p,y=24;};
 for(int n=1;n<=MW;n++){vector<int>k(4+n,0);if(n%2==0)k.insert(k.end(),n,1);shuffle(k.begin(),k.end(),r);double x,y;
  for(int q:k){edge(x,y);double sd=q?2.4:1.6;double a=12+sd*g(r),b=12+sd*g(r);trace(S,q,x,y,a,b,3+6*u(r));}
  if(n%3==0)for(int i=0;i<2;i++){edge(x,y);double a=11.1+1.8*u(r),b=11.1+1.8*u(r);trace(S,2,x,y,a,b,0);}
  S.we.push_back(S.s.size());}
 return S;}
struct L{U w[4];};
struct World{int hp[2560];uint8_t ty[2560];L o[10],s[3][10];
 static L nb(const L&a){L r;const U l=0xfffefffefffefffeULL,h=0x7fff7fff7fff7fffULL;for(int i=0;i<4;i++)r.w[i]=a.w[i]|((a.w[i]<<1)&l)|((a.w[i]>>1)&h)|(a.w[i]<<16)|(a.w[i]>>16)|(i?a.w[i-1]>>48:0)|(i<3?a.w[i+1]<<48:0);return r;}
 bool has(int c){return o[c>>8].w[(c>>6)&3]>>(c&63)&1;}
 void set(int c){o[c>>8].w[(c>>6)&3]|=1ULL<<(c&63);} void clr(int c){o[c>>8].w[(c>>6)&3]&=~(1ULL<<(c&63));hp[c]=0;}
 bool sup(int z0){bool ok=true;for(int z=z0;z<10;z++){L a,b,c;
   if(z==0){s[0][0]=s[1][0]=s[2][0]=o[0];continue;}
   L&O=o[z];a=s[0][z-1];if(z==2)for(int y=7;y<=8;y++)for(int x=7;x<=8;x++){int q=y*16+x;a.w[q>>6]|=1ULL<<(q&63);}
   for(int i=0;i<4;i++)a.w[i]&=O.w[i];b=nb(a);for(int i=0;i<4;i++)b.w[i]=(b.w[i]|s[1][z-1].w[i])&O.w[i];
   c=nb(b);bool ch=false;for(int i=0;i<4;i++){c.w[i]=(c.w[i]|s[2][z-1].w[i])&O.w[i];U k=O.w[i]&~c.w[i];while(k){int q=__builtin_ctzll(k);k&=k-1;clr(z*256+i*64+q);ok=false;}}
   s[0][z]=a;s[1][z]=b;s[2][z]=c;(void)ch;}
  return ok;}
 bool load(const F&f){memset(this,0,sizeof *this);for(auto&b:f){set(b.c);hp[b.c]=ST[b.t];ty[b.c]=b.t;}return sup(0);}
};
int cost(const F&f){int c=0;for(auto&b:f)c+=CO[b.t];return c;}
thread_local int lastKind;
double sim(const World&W0,const F&f,int money,const Siege&S,double fr=0.3){World W=W0;double core=100;int i=0;
 for(int n=1;n<=MW;n++){int st=i,E=S.we[n-1];for(;i<E;i++){const Shot&s=S.s[i];
   if(s.kind==1){for(int j=s.b;j<s.e;j++){int c=S.c[j];if(c==CORE)break;if(W.hp[c]>0){if(W.ty[c]!=1)break;int q[8],m=1;q[0]=c;for(int a=0;a<m&&m<8;a++){int d=q[a],x=d&15,y=d>>4&15,z=d>>8;
      auto t=[&](int e){if(m<8&&W.hp[e]>0&&W.ty[e]==1){for(int k=0;k<m;k++)if(q[k]==e)return;q[m++]=e;}};
      if(z<9)t(d+256);if(x<15)t(d+1);if(x)t(d-1);if(y<15)t(d+16);if(y)t(d-16);if(z)t(d-256);}
      int mz=9;for(int k=0;k<m;k++){W.clr(q[k]);mz=min(mz,q[k]>>8);}W.sup(mz);break;}}continue;}
   int D=s.kind==2?200+20*n:60+6*n;
   for(int j=s.b;j<s.e&&D>0;j++){int c=S.c[j];if(c==CORE){core-=D;if(core<=0){lastKind=s.kind;return n-1+fr*(i-st)/(E-st);}break;}
    int h=W.hp[c];if(h>0){if(h>D){W.hp[c]-=D;D=0;}else{D-=h;W.clr(c);W.sup(c>>8);}}}
  }
  for(auto&b:f)if(!W.hp[b.c]&&money>=CO[b.t]){int z=b.c>>8,x=b.c&15,y=b.c>>4&15;if(z==0||(z==2&&x>=7&&x<=8&&y>=7&&y<=8)||W.hp[b.c-256]>0){money-=CO[b.t];W.set(b.c);W.hp[b.c]=ST[b.t];}}
  W.sup(0);
 }
 return MW;}
bool okc(int x,int y,int z){if(x<0||y<0||z<0||x>15||y>15||z>9)return false;if(z==0&&x>=5&&x<=10&&y>=5&&y<=10)return false;if(z<2&&x>=7&&x<=8&&y>=7&&y<=8)return false;return true;}
void save(const F&f,const char*fn){FILE*o=fopen(fn,"w");fprintf(o,"{\"blocks\": [");bool a=0;const char*N[]={"","wood","stone","iron"};for(auto&b:f){fprintf(o,"%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",a?", ":"",(b.c&15)+4,(b.c>>4&15)+4,b.c>>8,N[b.t]);a=1;}fprintf(o,"]}\n");fclose(o);}
F loadf(const char*fn){ifstream i(fn);string s((istreambuf_iterator<char>(i)),{});F f;size_t p=0;while((p=s.find("{\"x\"",p))!=string::npos){int x,y,z;char t[20];sscanf(s.c_str()+p,"{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%[a-z]",&x,&y,&z,t);f.push_back({(u16)(z*256+(y-4)*16+x-4),(uint8_t)(t[0]=='w'?1:t[0]=='s'?2:3)});p++;}return f;}
vector<int> orbit(int c,int g){int x=c&15,y=c>>4&15,z=c>>8;vector<int>r;auto a=[&](int x,int y){int d=z*256+y*16+x;if(find(r.begin(),r.end(),d)==r.end())r.push_back(d);};
 a(x,y);if(g==2)a(15-x,15-y);if(g==3)a(y,x);if(g>=4){a(15-y,x);a(15-x,15-y);a(y,15-x);}if(g==8){a(y,x);a(15-x,y);a(15-y,15-x);a(x,15-y);}return r;}
F init(int v,mt19937_64&r){F f;auto A=[&](int x,int y,int z,int t){f.push_back({(u16)(z*256+y*16+x),(uint8_t)t});};
 // ram ring
 int th=v%3==0?1:v%3==1?3:2;
 for(int k=0;k<th;k++)for(int y=4-k;y<=11+k;y++)for(int x=4-k;x<=11+k;x++)if(x==4-k||x==11+k||y==4-k||y==11+k)A(x,y,0,th==1?3:th==3?(k==0?2:1):2);
 for(int z=2;z<5;z++)for(int y=7;y<9;y++)for(int x=7;x<9;x++)A(x,y,z,2);
 for(int z=2;z<4;z++)for(int y=6;y<10;y++)for(int x=6;x<10;x++)if(!(x>6&&x<9&&y>6&&y<9))A(x,y,z,v&1?2:1);
 return f;}
mutex mu;
struct Best{F f;double v=-1;};
int main(int ac,char**av){string m=av[1];
 if(m=="eval"){F f=loadf(av[2]);MW=40;World W;bool ok=W.load(f);int k[3]={0,0,0};double s=0,ss=0;int N=ac>3?atoi(av[3]):10000;
  for(int i=0;i<N;i++){Siege S=gen(900000000ULL+i);lastKind=0;double v=sim(W,f,1000-cost(f),S,0);k[lastKind]++;s+=v;ss+=v*v;}
  s/=N;printf("ok%d cost %d n %zu mean %.3f sd %.3f boulder %d ram %d\n",ok,cost(f),f.size(),s,sqrt(ss/N-s*s),k[0],k[2]);return 0;}
 // opt secs out T0 T1 N [starts...]
 double secs=atof(av[2]);const char*out=av[3];double T0=atof(av[4]),T1=atof(av[5]);int N=atoi(av[6]);int g1=atoi(av[7]);int seed=atoi(av[8]);vector<F>st;for(int i=9;i<ac;i++)st.push_back(loadf(av[i]));
 int NT=thread::hardware_concurrency();vector<Siege>V(4000);{vector<thread>t;for(int k=0;k<NT;k++)t.emplace_back([&,k]{for(size_t i=k;i<V.size();i+=NT)V[i]=gen(500000000ULL+seed*100000+i);});for(auto&x:t)x.join();}
 auto t0=chrono::steady_clock::now();auto el=[&]{return chrono::duration<double>(chrono::steady_clock::now()-t0).count()/secs;};
 vector<Best>I(NT);Best G;vector<thread>th;
 for(int k=0;k<NT;k++)th.emplace_back([&,k]{mt19937_64 r(seed*1000+k+77);auto u=[&]{return (r()>>11)*0x1p-53;};
  vector<Siege>S(N);auto regen=[&]{for(auto&s:S)s=gen(r());};regen();
  F cur=st.size()?st[k%st.size()]:init(k,r);vector<double>cs(N),ns(N);World W;
  auto full=[&](const F&f,vector<double>&o){W.load(f);int M=1000-cost(f);double s=0;for(int i=0;i<N;i++)s+=o[i]=sim(W,f,M,S[i]);return s/N;};
  double cv=full(cur,cs);long it=0,ac=0;int ep=0;const int EP=10;double p;
  while((p=el())<1){it++;
   if(int(p*EP)>ep){ep=int(p*EP);W.load(cur);double v=0;int M=1000-cost(cur);for(auto&s:V)v+=sim(W,cur,M,s,0);v/=V.size();
     {lock_guard<mutex>l(mu);I[k]={cur,v};if(v>G.v){G={cur,v};save(cur,out);}printf("p%.1f k%d it%ld acc%ld train %.3f val %.3f cost %d n%zu\n",p,k,it,ac,cv,v,cost(cur),cur.size());fflush(stdout);
      if(ep>=3){int a=r()%NT,b=r()%NT;for(int q:{a,b})if(I[q].v>v+0.03){cur=I[q].f;v=I[q].v;}}}
     regen();cv=full(cur,cs);}
   double T=T0*pow(T1/T0,p);F f=cur;int ops=1+(u()<.5)+(u()<.25);bool bad=false;int gg=u()<(p<.5?.8:.4)?g1:(int[]){1,2,3,4}[r()%4];
   for(int o=0;o<ops&&!bad;o++){int g=gg;double q=u();
    if(f.empty())break;
    if(q<.35){ // add
     int c;int pos=f.size();if(u()<.2){c=(r()%256)+(r()%3?0:256*(r()%10));}else{int i=r()%f.size();c=f[i].c;int x=c&15,y=c>>4&15,z=c>>8;int d=r()%7;if(d==0)x++;if(d==1)x--;if(d==2)y++;if(d==3)y--;if(d==4)z--;if(d>4)z++;if(!okc(x,y,z)){bad=1;break;}c=z*256+y*16+x;pos=i+1;}
     if(!okc(c&15,c>>4&15,c>>8)){bad=1;break;}
     if(u()<.4)pos=r()%(f.size()+1);else if(u()<.4)pos=f.size();
     double w=u();int t=w<.45?1:w<.88?2:3;F ins;for(int d:orbit(c,g)){bool h=0;for(auto&b:f)if(b.c==d)h=1;if(!h)ins.push_back({(u16)d,(uint8_t)t});}
     if(ins.empty()){bad=1;break;}f.insert(f.begin()+pos,ins.begin(),ins.end());
    }else{int i=r()%f.size();auto O=orbit(f[i].c,g);auto in=[&](const B&b){return find(O.begin(),O.end(),b.c)!=O.end();};
     if(q<.6){f.erase(remove_if(f.begin(),f.end(),in),f.end());}
     else if(q<.82){int t=1+r()%3;for(auto&b:f)if(in(b))b.t=t;}
     else{F mv;for(auto&b:f)if(in(b))mv.push_back(b);f.erase(remove_if(f.begin(),f.end(),in),f.end());int pos=r()%(f.size()+1);if(u()<.3)pos=u()<.5?0:f.size();f.insert(f.begin()+pos,mv.begin(),mv.end());}
    }}
   if(bad||f.empty())continue;
   if(!W.load(f)){F h;for(auto&b:f)if(W.hp[b.c]>0)h.push_back(b);f=h;W.load(f);}
   int M=1000-cost(f);if(M<0)continue;
   double thr=T*log(u());double sd=0,sq=0;int i=0;bool rej=false;
   for(;i<N;i++){ns[i]=sim(W,f,M,S[i]);double d=ns[i]-cs[i];sd+=d;sq+=d*d;if((i&31)==31&&i+1<N){double n=i+1,mn=sd/n,se=sqrt(max(sq/n-mn*mn,.01)/n);if(mn+2.2*se<thr){rej=1;break;}}}
   if(rej)continue;if(sd/N>=thr){cur=f;cs=ns;cv+=sd/N;ac++;}
  }
  W.load(cur);double v=0;for(auto&s:V)v+=sim(W,cur,1000-cost(cur),s,0);v/=V.size();lock_guard<mutex>l(mu);if(v>G.v){G={cur,v};save(cur,out);}printf("end k%d it%ld val %.3f cost %d\n",k,it,v,cost(cur));});
 for(auto&t:th)t.join();printf("best %.3f\n",G.v);}
