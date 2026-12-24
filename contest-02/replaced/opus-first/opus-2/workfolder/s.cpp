#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
using namespace std; typedef vector<int> VI;
#define ID(x,y,z) ((z)*576+(y)*24+(x))
const int CORE=5760, N=5760, COST[4]={0,1,3,14}, HP[4]={0,30,80,240};
const int W=20;
struct Shot{int off;short len;char kind;}; // 0 boulder 1 fire 2 ram
struct Siege{vector<short> p; vector<Shot> s[W+1];};
bool isCore(int x,int y,int z){return x>=11&&x<=12&&y>=11&&y<=12&&z<2;}
void trace(Siege&S,int wave,int kind,mt19937_64&r){
  uniform_real_distribution<double> U(0,1); normal_distribution<double> G(0,1);
  int e=r()%4; double a=.5+23*U(r),sx,sy; if(e==0)sx=0,sy=a; else if(e==1)sx=24,sy=a; else if(e==2)sx=a,sy=0; else sx=a,sy=24;
  double tx,ty,b=0,c=0,T=1;
  if(kind==2){tx=11.1+1.8*U(r);ty=11.1+1.8*U(r);}
  else{double sd=kind?2.4:1.6;tx=12+sd*G(r);ty=12+sd*G(r);double h=3+6*U(r);b=4*(h-.5)-.5;c=.5-b;T=(-b-sqrt(b*b-2*c))/(2*c);}
  vector<double> t={0,T};double dx=tx-sx,dy=ty-sy;
  for(int i=0;i<=24;i++){double q=(i-sx)/dx;if(q>0&&q<T)t.push_back(q);q=(i-sy)/dy;if(q>0&&q<T)t.push_back(q);}
  if(kind<2)for(int i=1;i<12;i++){double D=b*b-4*c*(.5-i);if(D>0){D=sqrt(D);for(double q:{(-b+D)/(2*c),(-b-D)/(2*c)})if(q>0&&q<T)t.push_back(q);}}
  sort(t.begin(),t.end());int off=S.p.size();
  for(size_t i=0;i+1<t.size();i++){if(t[i+1]-t[i]<1e-12)continue;double m=(t[i]+t[i+1])/2;int x=floor(sx+dx*m),y=floor(sy+dy*m),z=kind==2?0:floor(.5+b*m+c*m*m);
    if(x<0||y<0||z<0||x>23||y>23)continue; if(z>6)continue;
    if(isCore(x,y,z)){S.p.push_back(CORE);break;}
    if(x<3||y<3||x>20||y>20)continue;
    S.p.push_back(ID(x,y,z));}
  S.s[wave].push_back({off,(short)(S.p.size()-off),(char)kind});
}
Siege mk(uint64_t seed){Siege S;mt19937_64 r(seed*7919+13);for(int n=1;n<=W;n++){VI k(4+n,0);if(n%2==0)k.insert(k.end(),n,1);shuffle(k.begin(),k.end(),r);if(n%3==0){k.push_back(2);k.push_back(2);}for(int q:k)trace(S,n,q,r);}return S;}
struct B{short c;char t;}; typedef vector<B> D;
int cst(const D&d){int s=0;for(auto&b:d)s+=COST[b.t];return s;}
struct Sim{
  short hp[N+1];char ty[N+1],ds[N+1];VI lay[10];
  bool ground(int c){int z=c/576,y=c/24%24,x=c%24;return z==0||(z==2&&x>=11&&x<=12&&y>=11&&y<=12);}
  bool layer(int z,bool&died){ // recompute, return changed
    char o[600];auto&L=lay[z];int n=L.size();bool ch=false;
    for(int i=0;i<n;i++){int c=L[i];o[i]=ds[c];if(hp[c]>0)ds[c]=ground(c)?0:(z&&hp[c-576]>0?ds[c-576]:9);else ds[c]=9;}
    for(int v=1;v<=2;v++)for(int i=0;i<n;i++){int c=L[i];if(hp[c]>0&&ds[c]>v&&(ds[c-1]==v-1||ds[c+1]==v-1||ds[c-24]==v-1||ds[c+24]==v-1))ds[c]=v;}
    for(int i=0;i<n;i++){int c=L[i];if(hp[c]>0&&ds[c]>2){hp[c]=0;ds[c]=9;died=true;}if(ds[c]!=o[i])ch=true;}
    return ch;}
  bool sup(int z,bool all=false){bool d=false;for(;z<10;z++)if(!layer(z,d)&&!all)break;return d;}
  void brk(int c){int o=ds[c],z=c/576;ds[c]=9;bool ch=z<9&&hp[c+576]>0,lat=false;if(z&&o<2)for(int q:{c-1,c+1,c-24,c+24})lat|=hp[q]>0&&ds[q]>o;
    if(lat){bool d=false;ch|=layer(z,d);}if(ch)sup(z+1);}
  void init(const D&d){memset(hp,0,sizeof hp);memset(ty,0,sizeof ty);memset(ds,9,sizeof ds);for(auto&l:lay)l.clear();for(auto&b:d){hp[b.c]=HP[b.t];ty[b.c]=b.t;lay[b.c/576].push_back(b.c);}}
  double run(const Siege&S,const D&d,int money,int*why=0){init(d);sup(0,true);int core=100;double bonus=0;
    for(int n=1;n<=W;n++){
      for(auto&s:S.s[n]){const short*p=&S.p[s.off],*e=p+s.len;
        if(s.kind==1){for(;p<e;p++){if(*p==CORE)break;if(hp[*p]>0){if(ty[*p]==1){int q[9],k=1;q[0]=*p;hp[*p]=0;int zs=1<<(*p/576);
              for(int i=0;i<k&&k<8;i++)for(int dd:{576,1,-1,24,-24,-576}){int c=q[i]+dd;if(c<0||c>=N||hp[c]<=0||ty[c]!=1)continue;hp[c]=0;q[k++]=c;zs|=1<<(c/576);if(k==8)break;}
              for(int z=0;z<10;z++)if(zs>>z&1)sup(z);}break;}}continue;}
        int dm=s.kind?200+20*n:60+6*n;
        for(;p<e&&dm>0;p++){if(*p==CORE){core-=dm;if(core<=0){if(why)why[s.kind]++;return n-1+bonus;}break;}
          int h=hp[*p];if(h>0){if(h>dm){hp[*p]-=dm;break;}dm-=h;hp[*p]=0;brk(*p);}}
      }
      bonus=0.2*core/100;
      bool any=false;for(auto&b:d)if(hp[b.c]<=0&&money>=COST[b.t]&&(ground(b.c)||(b.c>=576&&hp[b.c-576]>0))){hp[b.c]=HP[b.t];money-=COST[b.t];any=true;}
      if(any)sup(0,true);
    }return W;}
};
vector<Siege> SG;
double ev(Sim&s,const D&d,int a,int b){int m=1000-cst(d);double t=0;for(int i=a;i<b;i++)t+=s.run(SG[i],d,m);return t/(b-a);}
bool okc(int x,int y,int z){if(x<3||y<3||x>20||y>20||z<0||z>6||isCore(x,y,z))return false;return !(z==0&&x>=9&&x<=14&&y>=9&&y<=14);}
VI orb(int c,int sym){int z=c/576,y=c/24%24,x=c%24;set<int>s;VI r;auto a=[&](int x,int y){int q=ID(x,y,z);if(s.insert(q).second)r.push_back(q);};
  a(x,y);if(sym==1)a(23-x,23-y);if(sym>=2){a(23-x,23-y);a(23-y,x);a(y,23-x);}if(sym==3){a(23-x,y);a(x,23-y);a(y,x);a(23-y,23-x);}return r;}
void out(const D&d,string f){ofstream o(f);o<<"{\"blocks\": [";const char*T[]={"","wood","stone","iron"};bool g=0;for(auto&b:d){if(g)o<<",\n";g=1;o<<"{\"x\": "<<b.c%24<<", \"y\": "<<b.c/24%24<<", \"z\": "<<b.c/576<<", \"type\": \""<<T[(int)b.t]<<"\"}";}o<<"]}\n";}
void sav(const D&d,string f){ofstream o(f);for(auto&b:d)o<<b.c<<" "<<(int)b.t<<"\n";}
D load(string f){ifstream i(f);D d;int c,t;while(i>>c>>t)d.push_back({(short)c,(char)t});return d;}
void prune(Sim&s,D&d){s.init(d);s.sup(0,true);D e;for(auto&b:d)if(s.hp[b.c]>0)e.push_back(b);d=e;}
D start(int k){D d;auto add=[&](int x,int y,int z,int t){if(!okc(x,y,z))return;for(int c:orb(ID(x,y,z),3)){bool f=0;for(auto&b:d)f|=b.c==c;if(!f)d.push_back({(short)c,(char)t});}};
  int rings=2+k%3,top=3+k/3%3;
  for(int r=0;r<rings;r++)for(int y=8-r;y<=11;y++)add(8-r,y,0,2);
  for(int z=2;z<2+top;z++)add(11,11,z,2);
  if(k%2){for(int y=8;y<=11;y++)add(8,y,1,2);for(int y=9;y<=11;y++)add(9,y,1,2);add(10,11,1,2);add(10,10,1,2);}
  for(int z=2;z<4;z++){add(10,11,z,2);add(10,10,z,2);}
  return d;}
int main(int ac,char**av){string mode=av[1];int n=atoi(av[2]);double secs=atof(av[3]);uint64_t base=atoll(av[4]);
  // opt n secs base T0 T1 symmode prefix files...
  int nt=thread::hardware_concurrency();if(getenv("NT"))nt=atoi(getenv("NT"));SG.resize(n);{vector<thread>v;atomic<int>I(0);for(int t=0;t<nt;t++)v.emplace_back([&]{int i;while((i=I++)<n)SG[i]=mk(base+i);});for(auto&t:v)t.join();}
  if(mode=="json"){out(load(av[5]),av[6]);return 0;}
  if(mode=="eval"){for(int f=5;f<ac;f++){D d=load(av[f]);int why[3]={0};vector<double> r(n);vector<thread>v;mutex M;atomic<int>I(0);int m=1000-cst(d);for(int t=0;t<nt;t++)v.emplace_back([&]{Sim s;int w[3]={0},i;while((i=I++)<n)r[i]=floor(s.run(SG[i],d,m,w));lock_guard<mutex>l(M);for(int k=0;k<3;k++)why[k]+=w[k];});for(auto&t:v)t.join();double a=0,b=0;for(double x:r)a+=x,b+=x*x;a/=n;printf("%s %.4f sd %.2f cost %d blocks %zu boulder %d ram %d\n",av[f],a,sqrt(b/n-a*a),cst(d),d.size(),why[0],why[2]);}return 0;}
  double T0=atof(av[5]),T1=atof(av[6]);int symmode=atoi(av[7]);string pre=av[8];vector<D> ini;for(int f=9;f<ac;f++)ini.push_back(load(av[f]));
  auto t0=chrono::steady_clock::now();vector<pair<double,D>> res(nt);vector<thread>v;
  for(int t=0;t<nt;t++)v.emplace_back([&,t]{mt19937 r(base*31+t+1);auto R=[&](int k){return (int)(r()%k);};Sim s;D cur=ini.size()?ini[t%ini.size()]:start(t);prune(s,cur);while(cst(cur)>1000)cur.pop_back(),prune(s,cur);
    double cv=ev(s,cur,0,n),bv=cv;D best=cur;int it=0;uniform_real_distribution<double>U(0,1);vector<double> cs(n),ns(n);for(int i=0;i<n;i++)cs[i]=ev(s,cur,i,i+1);
    for(;;it++){double f=chrono::duration<double>(chrono::steady_clock::now()-t0).count()/secs;if(f>=1)break;double T=T0*pow(T1/T0,f);
      D d=cur;int sym=symmode==3?(R(8)?3:2):symmode==2?(R(3)?2:3):R(4);
      auto rem=[&](const VI&o){D e;for(auto&b:d)if(find(o.begin(),o.end(),b.c)==o.end())e.push_back(b);d=e;};
      auto type=[&]{int q=R(20);return q<9?1:q<18?2:3;};
      auto add=[&](int c,int ty){int x=c%24,y=c/24%24,z=c/576;if(!okc(x,y,z))return;VI o=orb(c,sym);rem(o);int pos=R(d.size()+1);int lo=0;if(z&&R(4))for(size_t i=0;i<d.size();i++)for(int q:o)if(d[i].c==q-576)lo=i+1;pos=max(pos,lo);D ins;for(int q:o)ins.push_back({(short)q,(char)ty});d.insert(d.begin()+pos,ins.begin(),ins.end());};
      auto cand=[&]{if(R(4)==0||cur.empty())return ID(3+R(18),3+R(18),0);if(R(12)==0)return ID(11+R(2),11+R(2),2+R(6));int c=cur[R(cur.size())].c;int D6[6]={576,1,-1,24,-24,-576};int q=c+D6[R(6)];return q<0||q>=N?c:q;};
      int k=1+(R(3)==0)+(R(8)==0);while(k--){if(d.empty())break;int m=R(100);B b=d[R(d.size())];
        if(m<30)add(cand(),type());
        else if(m<50)rem(orb(b.c,sym));
        else if(m<65){VI o=orb(b.c,sym);int ty=type();for(auto&q:d)if(find(o.begin(),o.end(),q.c)!=o.end())q.t=ty;}
        else if(m<80){VI o=orb(b.c,sym);D mv;for(auto&q:d)if(find(o.begin(),o.end(),q.c)!=o.end())mv.push_back(q);rem(o);d.insert(d.begin()+R(d.size()+1),mv.begin(),mv.end());}
        else {rem(orb(b.c,sym));add(cand(),R(2)?b.t:type());}}
      prune(s,d);if(cst(d)>1000||d.empty())continue;
      double thr=cv+T*log(U(r)+1e-12);double e=0,sd=0,sq=0;bool rej=false;int m=1000-cst(d);for(int i=0;i<n;i++){ns[i]=s.run(SG[i],d,m);e+=ns[i];double q=ns[i]-cs[i];sd+=q;sq+=q*q;int k=i+1;
        if(k%25==0&&k<n){double md=sd/k,se=sqrt((max(sq/k-md*md,0.0)+.05)/k);if(md<thr-cv-1.4*se){rej=true;break;}}}
      if(rej)continue;e/=n;
      if(e>=thr){cur=d;cv=e;cs=ns;if(e>bv){bv=e;best=d;}}
    }
    res[t]={bv,best};sav(best,pre+to_string(t)+".txt");printf("%d it %d %.3f cost %d nb %zu\n",t,it,bv,cst(best),best.size());});
  for(auto&t:v)t.join();int b=0;for(int t=0;t<nt;t++)if(res[t].first>res[b].first)b=t;out(res[b].second,pre+"best.json");printf("best %d\n",b);
}
