#include <vector>
#include <random>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <string>
#include <fstream>
#include <chrono>
#include <thread>
#include <mutex>
using namespace std; typedef uint16_t u16; typedef uint32_t u32;
const int MW=26; const int COST[4]={0,1,3,14},STR[4]={0,30,80,240};
inline int ID(int x,int y,int z){return z*576+y*24+x;}
inline bool isCore(int x,int y,int z){return z<2&&(x==11||x==12)&&(y==11||y==12);}
struct Shot{int kind;int off,len;};
struct Siege{vector<u16>c;vector<Shot>s;int st[MW+2];};
void edge(mt19937_64&r,double&x,double&y){uniform_real_distribution<double>U(0,1);int e=r()%4;double p=.5+23*U(r);
 if(e==0)x=0,y=p;else if(e==1)x=24,y=p;else if(e==2)y=0,x=p;else y=24,x=p;}
Siege gen(uint64_t seed){mt19937_64 r(seed*7919+13);uniform_real_distribution<double>U(0,1);normal_distribution<double>N(0,1);Siege g;
 for(int n=1;n<=MW;n++){g.st[n]=g.s.size();vector<int>k(4+n,0);if(n%2==0)k.insert(k.end(),n,1);shuffle(k.begin(),k.end(),r);if(n%3==0)k.insert(k.end(),2,2);
  for(int q:k){double sx,sy,tx,ty,h=0;edge(r,sx,sy);if(q==2){tx=11.1+1.8*U(r);ty=11.1+1.8*U(r);}else{double sd=q?2.4:1.6;h=3+6*U(r);tx=12+sd*N(r);ty=12+sd*N(r);}
   vector<double>T;T.push_back(0);double te;double b=4*h-2.5,c=3-4*h;
   if(q==2)te=1;else te=(-b-sqrt(b*b-4*c*.5))/(2*c);
   for(int i=0;i<=24;i++){double t;if(tx!=sx){t=(i-sx)/(tx-sx);if(t>0&&t<te)T.push_back(t);}if(ty!=sy){t=(i-sy)/(ty-sy);if(t>0&&t<te)T.push_back(t);}}
   if(q!=2)for(int i=1;i<10;i++){double D=b*b-4*c*(.5-i);if(D>0){D=sqrt(D);for(double t:{(-b+D)/(2*c),(-b-D)/(2*c)})if(t>0&&t<te)T.push_back(t);}}
   T.push_back(te);sort(T.begin(),T.end());Shot s{q,(int)g.c.size(),0};
   for(size_t i=0;i+1<T.size();i++){if(T[i+1]-T[i]<1e-12)continue;double t=(T[i]+T[i+1])/2;int x=floor(sx+(tx-sx)*t),y=floor(sy+(ty-sy)*t),z=q==2?0:(int)floor(.5+b*t+c*t*t);
    if(x<0||y<0||z<0||x>23||y>23||z>9)continue;
    if(isCore(x,y,z)){g.c.push_back(65535);break;}
    g.c.push_back(ID(x,y,z));}
   s.len=g.c.size()-s.off;g.s.push_back(s);}}
 g.st[MW+1]=g.s.size();return g;}
struct Blk{u16 id;uint8_t t;};
struct Sim{int hp[5760];uint8_t ty[5760];u32 B[10][26],S[10][3][26];
 void level(int z){static const u32 Z[26]={0};const u32*b0=z?S[z-1][0]:Z,*b1=z?S[z-1][1]:Z,*b2=z?S[z-1][2]:Z;u32*s0=S[z][0],*s1=S[z][1],*s2=S[z][2],*b=B[z];
  u32 t[26];for(int y=0;y<26;y++)t[y]=z?b0[y]:~0u;if(z==2){t[12]|=3<<11;t[13]|=3<<11;}
  for(int y=0;y<26;y++)s0[y]=b[y]&t[y];
  for(int y=1;y<25;y++)s1[y]=b[y]&(b1[y]|s0[y]|s0[y]<<1|s0[y]>>1|s0[y-1]|s0[y+1]);
  for(int y=1;y<25;y++)s2[y]=b[y]&(b2[y]|s1[y]|s1[y]<<1|s1[y]>>1|s1[y-1]|s1[y+1]);}
 int sup(int z0,bool all){int k=0;for(int z=z0;z<10;z++){u32 o[3][26];memcpy(o,S[z],sizeof o);level(z);
   for(int y=1;y<25;y++){u32 d=B[z][y]&~S[z][2][y];while(d){int x=__builtin_ctz(d);d&=d-1;hp[ID(x,y-1,z)]=0;k++;B[z][y]&=~(1u<<x);}}
   if(!all&&!memcmp(o,S[z],sizeof o))break;}return k;}
 void kill(int id){hp[id]=0;B[id/576][id%576/24+1]&=~(1u<<(id%24));}
 bool init(const vector<Blk>&v){memset(this,0,sizeof *this);for(auto&b:v){hp[b.id]=STR[b.t];ty[b.id]=b.t;B[b.id/576][b.id%576/24+1]|=1u<<(b.id%24);}return sup(0,true)==0;}
 int run(const Siege&g,const vector<Blk>&v,int money,int*cause){int core=100;
  for(int n=1;n<=MW;n++){
   for(int i=g.st[n];i<g.st[n+1];i++){const Shot&s=g.s[i];const u16*c=&g.c[s.off];
    if(s.kind==1){for(int j=0;j<s.len;j++){if(c[j]==65535)break;int id=c[j];if(hp[id]>0){if(ty[id]==1)fire(id);break;}}continue;}
    int d=s.kind==2?200+20*n:60+6*n;
    for(int j=0;j<s.len;j++){if(c[j]==65535){core-=d;if(core<=0){if(cause)cause[s.kind]++;return n-1;}break;}
     int id=c[j];if(hp[id]>0){if(hp[id]>d){hp[id]-=d;break;}d-=hp[id];kill(id);sup(id/576,false);if(d<=0)break;}}}
   bool any=false;for(auto&b:v)if(hp[b.id]<=0){if(money<COST[b.t])continue;int id=b.id,z=id/576;if(z){int q=id-576;if(hp[q]<=0&&!isCore(q%24,q%576/24,z-1))continue;}
     money-=COST[b.t];hp[id]=STR[b.t];B[z][id%576/24+1]|=1u<<(id%24);any=true;}
   if(any)sup(0,true);}
  return MW;}
 void fire(int id){int q[8],n=1;q[0]=id;int mz=id/576;for(int h=0;h<n&&n<8;h++){int c=q[h],x=c%24,y=c%576/24,z=c/576;
   int nb[6]={z<9?c+576:-1,x<23?c+1:-1,x>0?c-1:-1,y<23?c+24:-1,y>0?c-24:-1,z>0?c-576:-1};
   for(int k:nb){if(k<0||n>=8||hp[k]<=0||ty[k]!=1)continue;bool f=false;for(int i=0;i<n;i++)f|=q[i]==k;if(!f)q[n++]=k;}}
  for(int i=0;i<n;i++){mz=min(mz,q[i]/576);kill(q[i]);}
  sup(mz,true);}
};
struct Orb{uint8_t a,b,z,t;}; // a>=b, distance 0..11 from centre
typedef vector<Orb> Des;
void expand(const Des&d,vector<Blk>&v,int&cost){v.clear();cost=0;for(auto&o:d){int A[2]={12+o.a,11-o.a},C[2]={12+o.b,11-o.b};
  for(int i=0;i<2;i++)for(int j=0;j<2;j++){v.push_back({(u16)ID(A[i],C[j],o.z),o.t});cost+=COST[o.t];if(o.a!=o.b){v.push_back({(u16)ID(C[j],A[i],o.z),o.t});cost+=COST[o.t];}}}}
bool okcell(int a,int b,int z){return !(z<2&&a==0&&b==0)&&!(z==0&&a<=2&&b<=2);}
vector<Siege>G;
double eval(const vector<Blk>&v,int cost,int lo,int hi,double cut,Sim&w,int*cause=0,double*ref=0,double*out=0){Sim I;if(cost>1000||!I.init(v))return -1;double s=0;
 for(int i=lo;i<hi;i++){w=I;s+=w.run(G[i],v,1000-cost,cause);int q=i-lo+1;int x=q==40?0:q==120?1:q==300?2:-1;if(x>=0){static const double M[3]={.3,.15,.07};if(out)out[x]=s/q;if(ref&&s/q-ref[x]<cut-M[x])return -1;}}return s/(hi-lo);}
void save(const char*f,const Des&d){ofstream o(f);for(auto&q:d)o<<int(q.a)<<" "<<int(q.b)<<" "<<int(q.z)<<" "<<int(q.t)<<"\n";}
Des load(const char*f){Des d;ifstream i(f);int a,b,z,t;while(i>>a>>b>>z>>t)d.push_back({(uint8_t)a,(uint8_t)b,(uint8_t)z,(uint8_t)t});return d;}
void show(const Des&d){const char*c=".wsI";for(int z=0;z<10;z++){bool any=0;char m[12][13];memset(m,'.',sizeof m);for(auto&o:d)if(o.z==z)any=1,m[o.a][o.b]=c[o.t];if(!any)continue;printf("z%d\n",z);for(int a=0;a<12;a++)printf("  %.*s\n",a+1,m[a]);}}
Des start(int k){Des d;int rings=2+k%3;int t=(k/3)%2?2:1;
 if(k%4==3){for(int b=0;b<=3;b++)d.push_back({3,(uint8_t)b,0,3});rings=0;}
 for(int z=2;z<6;z++)d.push_back({0,0,(uint8_t)z,(uint8_t)t});
 for(int a=3;a<3+rings;a++)for(int b=0;b<=a;b++)d.push_back({(uint8_t)a,(uint8_t)b,0,2});
 for(int z=1;z<4;z++)for(int b=0;b<=3;b++)d.push_back({3,(uint8_t)b,(uint8_t)z,(uint8_t)t});
 return d;}
int main(int c,char**v){string m=v[1];
 if(m=="eval"){int n=atoi(v[3]);G.resize(n);for(int i=0;i<n;i++)G[i]=gen(5000000+i);Des d=load(v[2]);vector<Blk>b;int cost;expand(d,b,cost);Sim w;int ca[3]={0};double e=eval(b,cost,0,n,-9,w,ca);printf("%s %.3f cost %d boulder %d ram %d\n",v[2],e,cost,ca[0],ca[2]);if(c>4)show(d);return 0;}
 if(m=="json"){Des d=load(v[2]);vector<Blk>b;int cost;expand(d,b,cost);const char*N[]={"","wood","stone","iron"};printf("{\"blocks\": [");for(size_t i=0;i<b.size();i++)printf("%s{\"x\":%d,\"y\":%d,\"z\":%d,\"type\":\"%s\"}",i?",":"",b[i].id%24,b[i].id%576/24,b[i].id/576,N[b[i].t]);puts("]}");return 0;}
 // sa secs N T0 T1 prefix nthreads seedbase [starts...]
 double secs=atof(v[2]);int N=atoi(v[3]);double T0=atof(v[4]),T1=atof(v[5]);string pre=v[6];int nt=atoi(v[7]);int sb=atoi(v[8]);vector<Des>st;for(int i=9;i<c;i++)st.push_back(load(v[i]));
 G.resize(N);for(int i=0;i<N;i++)G[i]=gen(sb+i);
 auto t0=chrono::steady_clock::now();vector<thread>th;mutex mu;
 for(int k=0;k<nt;k++)th.emplace_back([&,k]{mt19937 r(k*77+sb);auto R=[&](int n){return int(r()%n);};auto U=[&]{return r()/4294967296.0;};Sim w;vector<Blk>b;int cost;
  Des cur=st.empty()?start(k):st[k%st.size()];expand(cur,b,cost);double ref[3]={0},out[3]={0};double e=eval(b,cost,0,N,-9,w,0,0,ref),be=e;Des best=cur;long it=0;
  while(1){double el=chrono::duration<double>(chrono::steady_clock::now()-t0).count()/secs;if(el>=1)break;double T=T0*pow(T1/T0,el);
   Des d=cur;int reps=1+(R(3)==0)+(R(6)==0);
   for(int q=0;q<reps;q++){int p=R(10),n=d.size();auto find=[&](int a,int bb,int z){for(int i=0;i<(int)d.size();i++)if(d[i].a==a&&d[i].b==bb&&d[i].z==z)return i;return -1;};
    if(p<3){int a,bb,z; if(R(3)&&n){auto o=d[R(n)];a=o.a+R(3)-1;bb=o.b+R(3)-1;z=o.z+R(3)-1;}else a=R(8),bb=R(8),z=R(8);
      if(bb<0)bb=0;if(a<0)a=0;if(z<0)z=0;if(a>11||bb>11||z>9)continue;if(bb>a)swap(a,bb);if(!okcell(a,bb,z))continue;int i=find(a,bb,z);Orb o{(uint8_t)a,(uint8_t)bb,(uint8_t)z,(uint8_t)(1+R(20)%3)};if(R(3)==0&&o.t==3)o.t=1;
      if(i>=0)d[i].t=o.t;else{int pos=R(n+1);d.insert(d.begin()+pos,o);}}
    else if(p<5&&n){int i=R(n);d.erase(d.begin()+i);}
    else if(p<6&&n)d[R(n)].t=1+R(3);
    else if(p<8&&n){int i=R(n);Orb o=d[i];d.erase(d.begin()+i);d.insert(d.begin()+R(n),o);}
    else if(p==8&&n){int i=R(n),j=R(n);swap(d[i].t,d[j].t);}
    else if(n&&R(2)){
      auto o=d[R(n)];int t=R(4);if(!t){Des x;for(auto&z:d)if(!(z.a==o.a&&z.z==o.z))x.push_back(z);d=x;}else for(auto&z:d)if(z.a==o.a&&z.z==o.z)z.t=t;}
    else if(n){int a=R(8),z=R(6),t=1+R(2),bb;int pos=R(n+1);for(bb=0;bb<=a;bb++)if(okcell(a,bb,z)&&find(a,bb,z)<0){if(z&&R(4)&&find(a,bb,z-1)<0)continue;d.insert(d.begin()+min(pos,(int)d.size()),Orb{(uint8_t)a,(uint8_t)bb,(uint8_t)z,(uint8_t)t});}}
   }
   expand(d,b,cost);if(cost>1000)continue;double lim=e+T*log(U()+1e-12);double f=eval(b,cost,0,N,lim-e,w,0,ref,out);it++;
   if(f>=lim&&f>=0){cur=d;e=f;memcpy(ref,out,sizeof ref);if(e>be){be=e;best=cur;}}}
  lock_guard<mutex>l(mu);save((pre+to_string(k)).c_str(),best);printf("%d %.3f it %ld\n",k,be,it);});
 for(auto&t:th)t.join();}
