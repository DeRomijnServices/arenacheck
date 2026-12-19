#include <iostream>
#include <fstream>
#include <vector>
#include <map>
#include <set>
#include <random>
#include <algorithm>
#include <numeric>
#include <cmath>
#include <cstring>
#include <array>
#include <string>
#include <chrono>
#include <atomic>
#include <memory>
#include <thread>
#include <mutex>
using namespace std; typedef mt19937_64 R;
const int SX=26,SZ=26*26,N=26*26*12; // padded
inline int id(int x,int y,int z){return (x+1)+(y+1)*SX+(z+1)*SZ;}
const int HP[4]={0,30,80,240},C[4]={0,1,3,14};
const int CORE=9; const int D6[6]={SZ,1,-1,SX,-SX,-SZ};
int LO=4,HI=19; bool isCore[N];
struct Shot{int kind;int b,e;};
struct Siege{vector<short> c;vector<Shot> s;vector<int> w;};
double U(R&r){return uniform_real_distribution<double>(0,1)(r);}
void edge(R&r,double&x,double&y){int e=r()%4;double u=.5+23*U(r);if(e==0)x=0,y=u;else if(e==1)x=24,y=u;else if(e==2)x=u,y=0;else x=u,y=24;}
void trace(Siege&S,int kind,double x,double y,double tx,double ty,double h){
 Shot s;s.kind=kind;s.b=S.c.size();vector<double>t;double dx=tx-x,dy=ty-y,T=1;
 double z0=.5,a=0,b=0; if(kind<2){ // z=z0+b t+a t^2; a+b=.5 ; a/4+b/2=h-.5
  a=2*.5-4*(h-.5);b=.5-a; T=(-b-sqrt(b*b-4*a*z0))/(2*a);
  for(int k=1;k<=10;k++){double q=b*b-4*a*(z0-k);if(q>0){q=sqrt(q);for(double v:{(-b-q)/(2*a),(-b+q)/(2*a)})if(v>0&&v<T)t.push_back(v);}}}
 for(int k=0;k<=24;k++){if(dx!=0){double v=(k-x)/dx;if(v>0&&v<T)t.push_back(v);}if(dy!=0){double v=(k-y)/dy;if(v>0&&v<T)t.push_back(v);}}
 t.push_back(0);t.push_back(T);sort(t.begin(),t.end());
 for(size_t i=0;i+1<t.size();i++){if(t[i+1]-t[i]<1e-12)continue;double m=(t[i]+t[i+1])/2;int X=floor(x+dx*m),Y=floor(y+dy*m),Z=kind<2?floor(z0+b*m+a*m*m):0;
  if(X<LO||X>HI||Y<LO||Y>HI||Z<0||Z>9)continue;int c=id(X,Y,Z);S.c.push_back(c);if(isCore[c])break;}
 s.e=S.c.size();S.s.push_back(s);}
Siege gen(R&r){Siege S;normal_distribution<double>g;S.w.push_back(0);
 for(int n=1;n<=40;n++){vector<int>k(4+n,0);if(n%2==0)k.insert(k.end(),n,1);shuffle(k.begin(),k.end(),r);
  for(int q:k){double x,y;edge(r,x,y);double sd=q?2.4:1.6;double tx=12+sd*g(r),ty=12+sd*g(r);trace(S,q,x,y,tx,ty,3+6*U(r));}
  if(n%3==0)for(int i=0;i<2;i++){double x,y;edge(r,x,y);double tx=11.1+1.8*U(r),ty=11.1+1.8*U(r);trace(S,2,x,y,tx,ty,0);}
  S.w.push_back(S.s.size());}return S;}
typedef vector<pair<short,char>> Fort;
struct Sim{int hp[N];char ty[N];signed char s[N];Fort f;vector<int>l[3];
 Sim(){memset(hp,0,sizeof hp);memset(ty,0,sizeof ty);memset(s,0,sizeof s);for(int i=0;i<N;i++)if(isCore[i])ty[i]=CORE;}
 static bool base(int c){return c<2*SZ||isCore[c-SZ];}
 void support(){for(auto&v:l)v.clear();
  for(auto&p:f){s[p.first]=9;if(ty[p.first]&&base(p.first))l[0].push_back(p.first);}
  for(int k=0;k<3;k++)for(size_t i=0;i<l[k].size();i++){int c=l[k][i];if(s[c]<=k)continue;s[c]=k;
   int u=c+SZ;if(ty[u]&&ty[u]!=CORE&&s[u]>k)l[k].push_back(u);
   if(k<2)for(int d=1;d<5;d++){u=c+D6[d];if(ty[u]&&ty[u]!=CORE&&s[u]>k+1)l[k+1].push_back(u);}}
  for(auto&p:f)if(ty[p.first]&&s[p.first]==9)ty[p.first]=0;}
 void kill(int c){ty[c]=0;bool need=ty[c+SZ]!=0;int k=s[c]+1;for(int d=1;d<5;d++){int u=c+D6[d];if(ty[u]&&ty[u]!=CORE&&s[u]>=k)need=1;}if(need)support();}
 double run(const Siege&S,int*rep=0){for(auto&p:f){ty[p.first]=p.second;hp[p.first]=HP[(int)p.second];}support();
  int cost=0;for(auto&p:f)cost+=C[(int)p.second];int money=1000-cost;double core=100;int n;
  for(n=1;n<=40;n++){for(int i=S.w[n-1];i<S.w[n];i++){const Shot&q=S.s[i];
    if(q.kind==1){for(int j=q.b;j<q.e;j++){int c=S.c[j];if(!ty[c])continue;if(ty[c]==1){int Q[8],m=1;Q[0]=c;ty[c]=0;for(int a=0;a<m&&m<8;a++)for(int d=0;d<6&&m<8;d++){int u=Q[a]+D6[d];if(ty[u]==1){ty[u]=0;Q[m++]=u;}}support();}break;}continue;}
    int dm=q.kind==2?200+20*n:60+6*n;
    for(int j=q.b;j<q.e;j++){int c=S.c[j];if(!ty[c])continue;if(ty[c]==CORE){core-=dm;if(rep)rep[q.kind]+=dm;break;}
     if(hp[c]>dm){hp[c]-=dm;break;}dm-=hp[c];kill(c);if(!dm)break;}
    if(core<=0){clean();return n-1+0.5*(i-S.w[n-1])/(S.w[n]-S.w[n-1]);}}
   bool ch=0;if(money>0)for(auto&p:f){int c=p.first,t=p.second;if(!ty[c]&&C[t]<=money&&(base(c)||ty[c-SZ])){ty[c]=t;hp[c]=HP[t];money-=C[t];ch=1;}}
   if(ch)support();}
  clean();return 40;}
 void clean(){for(auto&p:f)ty[p.first]=0;}
};
int sym=8; vector<vector<short>> orb;vector<array<int,3>> oc;
void mkorb(){vector<char>seen(N,0);for(int z=0;z<7;z++)for(int x=LO;x<=HI;x++)for(int y=LO;y<=HI;y++){int c=id(x,y,z);if(seen[c]||isCore[c])continue;
  vector<short>o;int X=x,Y=y;for(int k=0;k<4;k++){for(int m=0;m<(sym==8?2:1);m++){int a=m?Y:X,b=m?X:Y,q=id(a,b,z);if(!seen[q]){seen[q]=1;o.push_back(q);}}int t=X;X=23-Y;Y=t;if(sym==1)break;}
  orb.push_back(o);oc.push_back({x,y,z});}}
typedef vector<pair<int,char>> G;
Fort expa(const G&g){Fort f;for(auto&p:g)for(short c:orb[p.first])f.push_back({c,p.second});return f;}
int cost(const Fort&f){int c=0;for(auto&p:f)c+=C[(int)p.second];return c;}
bool fix(Sim&S,G&g){S.f=expa(g);for(auto&p:S.f)S.ty[p.first]=p.second;S.support();G h;for(auto&p:g){bool k=1;for(short c:orb[p.first])k&=S.ty[c]!=0;if(k)h.push_back(p);}S.clean();g=h;S.f=expa(g);return cost(S.f)<=1000;}
double ev(Sim&S,const vector<Siege>&V,int a,int b){double t=0;for(int i=a;i<b;i++)t+=S.run(V[i]);return t;}
void save(const Fort&f,const char*fn){FILE*o=fopen(fn,"w");fprintf(o,"{\"blocks\": [");const char*nm[]={"","wood","stone","iron"};bool first=1;for(auto&p:f){int c=p.first;fprintf(o,"%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",first?"":",\n",c%SX-1,c/SX%SX-1,c/SZ-1,nm[(int)p.second]);first=0;}fprintf(o,"]}\n");fclose(o);}
void show(const Fort&f){map<int,char>m;int n[4]={};for(auto&p:f)m[p.first]=p.second,n[(int)p.second]++;printf("cost %d w%d s%d i%d\n",cost(f),n[1],n[2],n[3]);
 for(int y=5;y<=18;y++){for(int z=0;z<6;z++){for(int x=5;x<=18;x++){int c=id(x,y,z);putchar(isCore[c]?'#':m.count(c)?" wSI"[(int)m[c]]:'.');}putchar(' ');}puts("");}}
int main(int ac,char**av){ // secs sym seed nv [in.txt]
 double T0=getenv("T0")?atof(getenv("T0")):.04;
 double secs=atof(av[1]);sym=atoi(av[2]);int seed=atoi(av[3]);int NV=atoi(av[4]);
 for(int x=11;x<13;x++)for(int y=11;y<13;y++)for(int z=0;z<2;z++)isCore[id(x,y,z)]=1;mkorb();
 vector<int>o_of(N,-1);for(size_t i=0;i<orb.size();i++)for(short c:orb[i])o_of[c]=i;
 G init;if(ac>5){ifstream in(av[5]);int x,y,z,t;set<int>u;while(in>>x>>y>>z>>t){int o=o_of[id(x,y,z)];if(u.insert(o).second)init.push_back({o,(char)t});}}
 R mr(777+seed),hr(5);vector<Siege>V,H;for(int i=0;i<NV;i++)V.push_back(gen(mr));for(int i=0;i<3000;i++)H.push_back(gen(hr));
 int T=thread::hardware_concurrency();vector<G>best(T);vector<double>bs(T,-1);mutex mu;auto t0=chrono::steady_clock::now();auto el=[&]{return chrono::duration<double>(chrono::steady_clock::now()-t0).count();};
 atomic<long>its{0};vector<thread>th;
 for(int k=0;k<T;k++)th.emplace_back([&,k]{R r(seed*100+k);auto SP=make_unique<Sim>();Sim&S=*SP;G g=init;
  if(g.empty()){int w=1+k%4;int t0=1+k%3;for(int z=0;z<3;z++)for(size_t i=0;i<orb.size();i++)if(oc[i][2]==z){int d=max(max(11-oc[i][0],oc[i][0]-12),max(11-oc[i][1],oc[i][1]-12));if(d<=(z==0?w:1))g.push_back({(int)i,(char)(z==0&&d==1?t0:z==0?2:(k%4<2?1:2))});}}
  if(!fix(S,g))printf("bad init %d\n",cost(S.f));
  int B[4]={0,NV/16,NV/4,NV};double cp[4]={},np[4]={};
  auto full=[&]{S.f=expa(g);for(int i=0;i<3;i++)cp[i+1]=cp[i]+ev(S,V,B[i],B[i+1]);};full();
  double cur=cp[3]/NV;{lock_guard<mutex>l(mu);best[k]=g;bs[k]=cur;}double next=secs*.55;
  while(el()<secs){its++;double fr=el()/secs,tmp=T0*pow(.008/T0,fr);
   if(el()>next){next+=secs*.12;{lock_guard<mutex>l(mu);vector<int>ix(T);iota(ix.begin(),ix.end(),0);sort(ix.begin(),ix.end(),[&](int a,int b){return bs[a]>bs[b];});if(bs[k]<bs[ix[T/3]]){int j=ix[r()%max(1,T/3)];g=best[j];cur=bs[j];}}full();cur=cp[3]/NV;}
   G h=g;int nm=1+(r()%3==0)+(r()%6==0);for(int q=0;q<nm;q++){int m=r()%10;
    if(m<4||h.size()<2){
     int o;if(r()%4&&h.size()){int c=orb[h[r()%h.size()].first][0]+D6[r()%6];if(c<0||c>=N||o_of[c]<0)continue;o=o_of[c];}else o=r()%orb.size();
     int t=1+r()%3;bool fnd=0;for(auto&p:h)if(p.first==o)p.second=t,fnd=1;if(!fnd)h.insert(h.begin()+r()%(h.size()+1),{o,(char)t});}
    else if(m<5)h.erase(h.begin()+r()%h.size());
    else if(m<6)h[r()%h.size()].second=1+r()%3;
    else if(m<8){int a=r()%h.size();auto p=h[a];h.erase(h.begin()+a);h.insert(h.begin()+r()%(h.size()+1),p);}
    else if(m<9){int a=r()%h.size(),b=r()%h.size();swap(h[a].second,h[b].second);}
    else {int a=r()%h.size();int c=orb[h[a].first][0]+D6[r()%6];if(c<0||c>=N||o_of[c]<0)continue;int o=o_of[c];bool f=0;for(auto&p:h)f|=p.first==o;if(!f)h[a].first=o;}}
   if(!fix(S,h)||h==g)continue;
   double lim=cur+tmp*log(U(r)+1e-12);bool ok=1;
   for(int i=0;i<3;i++){np[i+1]=np[i]+ev(S,V,B[i],B[i+1]);if(i<2&&(np[i+1]-cp[i+1])/B[i+1]<lim-cur-(i?.1:.3)){ok=0;break;}}
   if(!ok)continue;double s=np[3]/NV;if(s>=lim){g=h;cur=s;memcpy(cp,np,sizeof cp);lock_guard<mutex>l(mu);if(s>bs[k]){bs[k]=s;best[k]=g;}}
  }});
 for(auto&t:th)t.join();
 vector<int>ix(T);iota(ix.begin(),ix.end(),0);sort(ix.begin(),ix.end(),[&](int a,int b){return bs[a]>bs[b];});
 printf("its %ld\n",its.load());double bb=-1;int bk=0;auto SP=make_unique<Sim>();Sim&S=*SP;for(int q=0;q<min(T,5);q++){int k=ix[q];S.f=expa(best[k]);double t=0,fl=0;int rep[3]={};for(auto&v:H){double x=S.run(v,rep);t+=x;fl+=floor(x);}printf("chain %d train %.3f test %.3f waves %.3f coredmg b%d ram%d\n",k,bs[k],t/H.size(),fl/H.size(),rep[0],rep[2]);if(t>bb)bb=t,bk=k;}
 Fort f=expa(best[bk]);show(f);string b="out"+string(av[3]);save(f,(b+".json").c_str());ofstream o(b+".txt");for(auto&p:f){int c=p.first;o<<c%SX-1<<' '<<c/SX%SX-1<<' '<<c/SZ-1<<' '<<(int)p.second<<"\n";}
}
