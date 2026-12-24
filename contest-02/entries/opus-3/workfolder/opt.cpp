#include "sim.h"
#include <thread>
#include <mutex>
struct Orb{int x,y,z,t;};
int SYM=8;
void expand(const Orb&o,vector<int>&out){int a=o.x,b=o.y;int P[8][2]={{a,b},{23-a,23-b},{23-b,a},{b,23-a},{b,a},{23-b,23-a},{23-a,b},{a,23-b}};out.clear();for(int i=0;i<SYM;i++){int c=id(P[i][0],P[i][1],o.z);if(find(out.begin(),out.end(),c)==out.end())out.push_back(c);}}
bool build(const vector<Orb>&g,Fort&F,vector<Blk>&L,int&money){F.clear();L.clear();int cost=0;vector<int>e;for(auto&o:g){expand(o,e);for(int c:e){int x=c%24,y=c%576/24,z=c/576;if(F.ty[c]||isCore(x,y,z)||(z==0&&x>8&&x<15&&y>8&&y<15))return false;F.set(c,o.t);L.push_back({c,o.t});cost+=COST[o.t];}}money=1000-cost;if(money<0)return false;return !F.fix(0,false,true);}
vector<Siege> SG;
double ev(const vector<Orb>&g,int a,int n,double cut,double*w=0,int*ca=0){static thread_local Fort F;static thread_local vector<Blk>L;int m;if(!build(g,F,L,m))return -1;double s=0,ww=0;for(int i=0;i<n;i++){Res r=run(F,L,m,SG[(a+i)%SG.size()]);s+=r.w+.3*r.f;ww+=r.w;if(ca)ca[r.cause]++;if(i==39&&s/40<cut-1.0)return s/40;if(i==119&&s/120<cut-.45)return s/120;}if(w)*w=ww/n;return s/n;}
void save(const vector<Orb>&g,string f){ofstream o(f);Fort F;vector<Blk>L;int m;build(g,F,L,m);const char*N[]={"","wood","stone","iron"};o<<"{\"blocks\": [";bool q=0;for(auto&b:L){if(q)o<<",\n";q=1;o<<"{\"x\":"<<b.c%24<<",\"y\":"<<b.c%576/24<<",\"z\":"<<b.c/576<<",\"type\":\""<<N[b.t]<<"\"}";}o<<"]}\n";}
void saveG(const vector<Orb>&g,string f){ofstream o(f);for(auto&b:g)o<<b.x<<" "<<b.y<<" "<<b.z<<" "<<b.t<<"\n";}
vector<Orb> load(string f){ifstream i(f);vector<Orb>g;Orb o;while(i>>o.x>>o.y>>o.z>>o.t)g.push_back(o);return g;}
int main(int c,char**v){ // opt secs nsiege T0 T1 sym seed outprefix [init...]
 double secs=atof(v[1]);int ns=atoi(v[2]);double T0=atof(v[3]),T1=atof(v[4]);SYM=atoi(v[5]);int seed=atoi(v[6]);string out=v[7];
 int NS=max(4000,ns);SG.resize(NS);vector<thread>th;int K=thread::hardware_concurrency();for(int k=0;k<K;k++)th.emplace_back([&,k]{for(int i=k;i<NS;i+=K)SG[i]=gen(seed*1000003ull+i);});for(auto&t:th)t.join();th.clear();
 mutex M;
 for(int k=0;k<K;k++)th.emplace_back([&,k]{R r(seed*100+k);vector<Orb>g;
  if(c>8)g=load(v[8+k%(c-8)]);else{int t=1+k%2;for(int d=8;d>8-(t==1?4:3);d--)for(int y=d;y<12;y++)g.push_back({d,y,0,t});for(int z=2;z<5;z++){g.push_back({11,11,z,2});g.push_back({10,11,z,2});g.push_back({10,10,z,2});g.push_back({9,11,z,2});}if(k%4>1)for(int z=1;z<4;z++)for(int y=8;y<12;y++)g.push_back({8,y,z,2});}
  auto st=chrono::steady_clock::now();int off=(k*ns)%NS;double cur=ev(g,off,ns,-9);double best=cur;auto bg=g;long it=0,phase=0;
  while(1){double el=chrono::duration<double>(chrono::steady_clock::now()-st).count()/secs;if(el>=1)break;
   if(el*8>phase+1){phase++;off=(off+ns*K)%NS;off=(off+17*phase)%NS;cur=ev(g,off,ns,-9);}
   double T=T0*pow(T1/T0,el);auto h=g;int m=r()%100;int n=h.size();
   int reps=(r()%4==0)?2:1;
   for(int q=0;q<reps;q++,m=r()%100){n=h.size();
   if(n==0||m<32){Orb o;if(n&&r()%4){o=h[r()%n];int d=r()%6;(d==0?o.x:d==1?o.x:d==2?o.y:d==3?o.y:o.z)+=(d==4||d==5)?(d==4?1:-1):(d&1?1:-1);}else{o={int(4+r()%8),int(4+r()%8),int(r()%8),2};}
     int z=r()%10;o.t=z<4?1:z<9?2:3;if(r()%2&&n)o.t=h[r()%n].t;if(o.x<0||o.y<0||o.x>23||o.y>23||o.z<0||o.z>9){continue;}h.insert(h.begin()+r()%(n+1),o);}
   else if(m<52)h.erase(h.begin()+r()%n);
   else if(m<67)h[r()%n].t=1+r()%3;
   else if(m<85){int i=r()%n;Orb o=h[i];h.erase(h.begin()+i);h.insert(h.begin()+r()%n,o);}
   else {int i=r()%n;Orb&o=h[i];int d=r()%6;if(d<2)o.x+=d*2-1;else if(d<4)o.y+=d*2-5;else o.z+=d*2-9;if(o.x<0||o.y<0||o.x>23||o.y>23||o.z<0||o.z>9)h=g;}
   }
   double e=ev(h,off,ns,cur);if(e<0)continue;it++;
   if(e>=cur||U(r)<exp((e-cur)/T)){g=h;cur=e;}
  }
  double w;int ca[4]={0,0,0,0};double f=ev(g,0,NS,-9,&w,ca);lock_guard<mutex>l(M);Fort F;vector<Blk>L;int mo;build(g,F,L,mo);int ct[4]={};for(auto&b:L)ct[b.t]++;
  printf("%d it %ld cur %.3f full %.3f waves %.3f money %d w%d s%d i%d cause b%d r%d cap%d\n",k,it,cur,f,w,mo,ct[1],ct[2],ct[3],ca[0],ca[2],ca[3]);saveG(g,out+to_string(k)+".g");save(g,out+to_string(k)+".json");});
 for(auto&t:th)t.join();}
