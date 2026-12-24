#include <vector>
#include <random>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <fstream>
#include <iostream>
#include <chrono>
#include <atomic>
#include <cstdio>
#include <thread>
#include <mutex>
using namespace std; typedef mt19937_64 R; typedef uint16_t u16;
static const int COST[4]={0,1,3,14},STR[4]={0,30,80,240};
#define ID(x,y,z) (((z)+1)*676+((y)+1)*26+(x)+1)
const int N=676*12; const int D[6]={676,1,-1,26,-26,-676};
bool coreC[N]; int WM=32;
double U(R&r){return uniform_real_distribution<double>(0,1)(r);}
double G(R&r){return normal_distribution<double>(0,1)(r);}
struct Shot{int off;int n;char k;};
struct Siege{vector<u16> c;vector<vector<Shot>> w;};
void edge(R&r,double&x,double&y){int e=r()%4;double u=.5+23*U(r);if(e==0)x=0,y=u;else if(e==1)x=24,y=u;else if(e==2)y=0,x=u;else y=24,x=u;}
void arc(R&r,double sd,Siege&S,Shot&s){double x,y;edge(r,x,y);double tx=12+sd*G(r),ty=12+sd*G(r),h=3+6*U(r);
 double c=3-4*h,b=.5-c; double dx=tx-x,dy=ty-y; double te=(-b-sqrt(b*b-4*c*.5))/(2*c);
 double ts[200];int n=0;ts[n++]=0;ts[n++]=te;
 for(int i=0;i<=24;i++){double t=(i-x)/dx;if(t>0&&t<te)ts[n++]=t;t=(i-y)/dy;if(t>0&&t<te)ts[n++]=t;}
 for(int i=1;i<=10;i++){double q=b*b-4*c*(.5-i);if(q>0){q=sqrt(q);double t=(-b+q)/(2*c);if(t>0&&t<te)ts[n++]=t;t=(-b-q)/(2*c);if(t>0&&t<te)ts[n++]=t;}}
 sort(ts,ts+n);s.off=S.c.size();
 for(int i=0;i+1<n;i++){double t=(ts[i]+ts[i+1])/2;int X=floor(x+dx*t),Y=floor(y+dy*t),Z=floor(.5+b*t+c*t*t);if(X<0||Y<0||X>23||Y>23||Z<0||Z>9)continue;int id=ID(X,Y,Z);S.c.push_back(id);if(coreC[id])break;}
 s.n=S.c.size()-s.off;}
void ram(R&r,Siege&S,Shot&s){double x,y;edge(r,x,y);double tx=11.1+1.8*U(r),ty=11.1+1.8*U(r),dx=tx-x,dy=ty-y;vector<double>ts{0,1};
 for(int i=0;i<=24;i++){double t=(i-x)/dx;if(t>0&&t<1)ts.push_back(t);t=(i-y)/dy;if(t>0&&t<1)ts.push_back(t);}
 sort(ts.begin(),ts.end());s.off=S.c.size();s.k=2;
 for(size_t i=0;i+1<ts.size();i++){double t=(ts[i]+ts[i+1])/2;int id=ID((int)floor(x+dx*t),(int)floor(y+dy*t),0);S.c.push_back(id);if(coreC[id])break;}
 s.n=S.c.size()-s.off;}
Siege gen(R&r){Siege S;S.w.resize(WM+1);for(int n=1;n<=WM;n++){auto&w=S.w[n];int f=n%2?0:n;vector<char>k(4+n,0);k.resize(4+n+f,1);shuffle(k.begin(),k.end(),r);
 for(char q:k){Shot s;s.k=q;arc(r,q?2.4:1.6,S,s);w.push_back(s);} if(n%3==0)for(int i=0;i<2;i++){Shot s;ram(r,S,s);w.push_back(s);}}return S;}
struct B{u16 c;char t;};
struct Sim{
 char ty[N];int hp[N];char st[N];vector<B> L;int zc[12];u16 cells[12][576];
 Sim(){memset(ty,0,sizeof ty);memset(st,9,sizeof st);memset(hp,0,sizeof hp);}
 int supp(int z0){int gone=0;for(int z=z0;z<10;z++){int n=zc[z];if(!n)continue;u16*c=cells[z];bool any=false;
   for(int i=0;i<n;i++){int k=c[i];if(!ty[k]){st[k]=9;continue;}any=true;int b=k-676;st[k]=(z==0||coreC[b])?0:(ty[b]?st[b]:9);}
   if(!any)continue;
   for(int p=0;p<2;p++)for(int i=0;i<n;i++){int k=c[i];if(ty[k]&&st[k]>p+1){if(st[k+1]==p||st[k-1]==p||st[k+26]==p||st[k-26]==p)st[k]=p+1;}}
   for(int i=0;i<n;i++){int k=c[i];if(ty[k]&&st[k]>2){ty[k]=0;hp[k]=0;st[k]=9;gone++;}}}
  return gone;}
 void load(const vector<B>&l){for(auto&b:L){ty[b.c]=0;hp[b.c]=0;st[b.c]=9;}L=l;memset(zc,0,sizeof zc);for(auto&b:L){int z=b.c/676-1;cells[z][zc[z]++]=b.c;}reset();}
 void reset(){for(auto&b:L){ty[b.c]=b.t;hp[b.c]=STR[(int)b.t];}supp(0);}
 void brk(int k){char s=st[k];ty[k]=0;hp[k]=0;st[k]=9;if(ty[k+676]||(ty[k+1]&&st[k+1]>s)||(ty[k-1]&&st[k-1]>s)||(ty[k+26]&&st[k+26]>s)||(ty[k-26]&&st[k-26]>s))supp(k/676-1);}
 double run(const Siege&S,int money,int*iw=0,int*why=0){reset();int core=100;
  for(int n=1;n<=WM;n++){int i=0,m=S.w[n].size();for(auto&s:S.w[n]){i++;const u16*c=&S.c[s.off];
    if(s.k==1){for(int j=0;j<s.n;j++){int k=c[j];if(coreC[k])break;if(ty[k]){if(ty[k]==1){u16 q[8];int a=0,b=1;q[0]=k;ty[k]=0;while(a<b){int u=q[a++];for(int d=0;d<6&&b<8;d++)if(ty[u+D[d]]==1){ty[u+D[d]]=0;q[b++]=u+D[d];}}int mz=99;for(int e=0;e<b;e++){hp[q[e]]=0;st[q[e]]=9;mz=min(mz,q[e]/676-1);}supp(mz);}break;}}}
    else{int d=s.k==2?200+20*n:60+6*n;for(int j=0;j<s.n;j++){int k=c[j];if(ty[k]){if(hp[k]>d){hp[k]-=d;break;}d-=hp[k];brk(k);if(d<=0)break;}
      else if(coreC[k]){core-=d;if(core<=0){if(iw)*iw=n-1;if(why)*why=s.k;return n-1+.6*i/m;}break;}}}
   }
   bool ch=false;for(auto&b:L)if(!ty[b.c]&&money>=COST[(int)b.t]){int u=b.c-676;if(b.c<1352||coreC[u]||ty[u]){ty[b.c]=b.t;hp[b.c]=STR[(int)b.t];money-=COST[(int)b.t];ch=true;}}
   if(ch)supp(0);
  }if(iw)*iw=WM;return WM;}
};
int SYM=8;
vector<int> orbit(int x,int y,int z){vector<int>v;auto a=[&](int x,int y){int k=ID(x,y,z);if(find(v.begin(),v.end(),k)==v.end())v.push_back(k);};
 if(SYM==1){a(x,y);return v;}
 a(x,y);a(23-x,23-y);a(23-y,x);a(y,23-x);if(SYM==8){a(y,x);a(23-y,23-x);a(23-x,y);a(x,23-y);}return v;}
struct Ge{int x,y,z,t;};
typedef vector<Ge> F;
bool okc(int x,int y,int z){if(x<0||y<0||x>23||y>23||z<0||z>9)return 0;if(coreC[ID(x,y,z)])return 0;if(z==0&&x>=9&&x<=14&&y>=9&&y<=14)return 0;return 1;}
void canon(int&x,int&y){if(SYM==1)return;if(SYM==4){for(int i=0;i<4&&!(x<12&&y<12);i++){int t=x;x=23-y;y=t;}return;}if(x>11)x=23-x;if(y>11)y=23-y;if(x>y)swap(x,y);}
vector<B> expd(const F&f,int&cost){vector<B>v;cost=0;for(auto&g:f)for(int k:orbit(g.x,g.y,g.z)){v.push_back({(u16)k,(char)g.t});cost+=COST[g.t];}return v;}
int at(const F&f,int x,int y,int z){for(size_t i=0;i<f.size();i++)if(f[i].x==x&&f[i].y==y&&f[i].z==z)return i;return -1;}
void add(F&f,int x,int y,int z,int t,int pos){canon(x,y);if(!okc(x,y,z))return;int i=at(f,x,y,z);if(i>=0){f[i].t=t;return;}pos=min(pos,(int)f.size());f.insert(f.begin()+pos,{x,y,z,t});}
int rt(R&r){int k=r()%10;return k<4?1:k<8?2:3;}
void mut(F&f,R&r){int k=r()%100;int n=f.size();if(!n)return;int i=r()%n;Ge g=f[i];int dx[]={1,-1,0,0,0,0},dy[]={0,0,1,-1,0,0},dz[]={0,0,0,0,1,1};
 if(k<18){f[i].t=rt(r);}
 else if(k<34)f.erase(f.begin()+i);
 else if(k<54){int d=r()%6;int t=r()%2?g.t:rt(r);int p=r()%2?i+1:r()%(n+1);add(f,g.x+dx[d],g.y+dy[d],g.z+dz[d],t,p);}
 else if(k<66){f.erase(f.begin()+i);int d=r()%6;add(f,g.x+dx[d],g.y+dy[d],g.z+(dz[d]?(r()%2?1:-1):0),g.t,i);}
 else if(k<80){f.erase(f.begin()+i);f.insert(f.begin()+r()%n,g);}
 else if(k<86){int j=r()%n;swap(f[i].t,f[j].t);}
 else if(k<91){int t=rt(r);for(auto&h:f)if(h.x==g.x&&h.y==g.y)h.t=t;}
 else if(k<96){int d=r()%4;int h=1+r()%4,z=r()%2?0:g.z;for(int e=0;e<h;e++)add(f,g.x+dx[d],g.y+dy[d],z+e,g.t,i+1+e);}
 else{int X=3+r()%9,Y=3+r()%9;add(f,X,Y,r()%3,rt(r),r()%(n+1));}
}
void prune(F&f,Sim&S){int c;auto v=expd(f,c);S.load(v);F o;for(auto&g:f)if(S.ty[ID(g.x,g.y,g.z)])o.push_back(g);f=o;}
F readf(const char*p){F f;ifstream i(p);Ge g;while(i>>g.x>>g.y>>g.z>>g.t)f.push_back(g);return f;}
void writef(const F&f,string p){ofstream s(p+".tmp");int c;for(auto&b:expd(f,c)){int k=b.c;s<<k%26-1<<' '<<k/26%26-1<<' '<<k/676-1<<' '<<(int)b.t<<'\n';}s.close();rename((p+".tmp").c_str(),p.c_str());}
void json(const F&f){ofstream s("fort.json");s<<"{\"blocks\": [";const char*T[]={"","wood","stone","iron"};bool q=0;int c;for(auto&b:expd(f,c)){int k=b.c;if(q)s<<", ";q=1;s<<"{\"x\": "<<k%26-1<<", \"y\": "<<k/26%26-1<<", \"z\": "<<k/676-1<<", \"type\": \""<<T[(int)b.t]<<"\"}";}s<<"]}\n";}
F tmpl(R&r,int id){F f;int m=99999;int H=3+r()%4,capt=r()%2?2:3,wt=1+r()%2;int ct=3+r()%4;for(int z=2;z<ct;z++)add(f,11,11,z,capt,m);
 int lo=8-(int)(r()%3);
 for(int L=8;L>=lo;L--)for(int z=0;z<(L==8?H:1);z++)for(int y=L;y<12;y++)add(f,L,y,z,L==8?wt:1+r()%2,m);
 if(r()%2)for(int x=9;x<12;x++)for(int y=x;y<12;y++)add(f,x,y,2,2,m);
 return f;}
int main(int c,char**v){
 for(int z=0;z<2;z++)for(int x=11;x<13;x++)for(int y=11;y<13;y++)coreC[ID(x,y,z)]=1;
 string m=v[1];
 if(m=="ev"){SYM=1;WM=40;int n=atoi(v[2]);R r(777);vector<Siege>S;for(int i=0;i<n;i++)S.push_back(gen(r));
  vector<thread>T;mutex mu;atomic<int> nx(3);for(int q=0;q<10;q++)T.emplace_back([&]{Sim*s=new Sim;int a;while((a=nx++)<c){F f=readf(v[a]);int co;auto l=expd(f,co);s->load(l);double t=0,t2=0;int why[3]={};for(auto&g:S){int w,y=0;s->run(g,1000-co,&w,&y);t+=w;t2+=w*w;why[y]++;}t/=n;lock_guard<mutex>g(mu);printf("%.3f se%.3f cost%d n%zu bould%d ram%d %s\n",t,sqrt((t2/n-t*t)/n),co,l.size(),why[0],why[2],v[a]);}});for(auto&t:T)t.join();return 0;}
 if(m=="json"){SYM=1;json(readf(v[2]));return 0;}
 // sa secs sym nsiege T0 T1 outprefix [starts...]
 double secs=atof(v[2]);int sym=atoi(v[3]),ns=atoi(v[4]);double T0=atof(v[5]),T1=atof(v[6]);string out=v[7];SYM=sym;
 int nt=10;vector<thread>T;auto t0=chrono::steady_clock::now();
 for(int q=0;q<nt;q++)T.emplace_back([&,q]{R r(time(0)*100+q);vector<Siege>S;for(int i=0;i<ns;i++)S.push_back(gen(r));Sim*s=new Sim;F cur;
  if(c>8){F a=readf(v[8+q%(c-8)]);for(auto g:a){int x=g.x,y=g.y;canon(x,y);if(at(cur,x,y,g.z)<0)cur.push_back({x,y,g.z,g.t});}}else cur=tmpl(r,q);
  int co;while(expd(cur,co),co>1000)cur.erase(cur.begin()+r()%cur.size());prune(cur,*s);
  auto full=[&](const F&f,vector<double>&o){int co;auto l=expd(f,co);s->load(l);double t=0;o.resize(ns);for(int i=0;i<ns;i++)t+=o[i]=s->run(S[i],1000-co);return t/ns;};
  vector<double>cs,o(ns);double cv=full(cur,cs),bv=cv;F best=cur;long it=0;double el=0,lp=0;
  while(1){el=chrono::duration<double>(chrono::steady_clock::now()-t0).count();if(el>secs)break;double T=T0*pow(T1/T0,el/secs);
   F f=cur;int k=1+(r()%2)+(r()%4==0)*2;while(k--)mut(f,r);prune(f,*s);if(f.empty())continue;int co;expd(f,co);while(co>1000){f.erase(f.begin()+r()%f.size());prune(f,*s);expd(f,co);}
   auto l=expd(f,co);s->load(l);double thr=T*log(U(r)+1e-12);double d=0,d2=0;int i=0;bool rej=0;
   for(;i<ns;i++){o[i]=s->run(S[i],1000-co);double e=o[i]-cs[i];d+=e;d2+=e*e;if((i&15)==15&&i+1<ns){int n=i+1;double M=d/n,se=sqrt(max(d2/n-M*M,.01)/n);if(M<thr-2.*se){rej=1;break;}}}
   it++;if(rej||d/ns<thr)continue;cur=f;cv+=d/ns;cs=o;if(cv>bv+1e-9){bv=cv;best=cur;if(el-lp>5){lp=el;writef(best,out+to_string(q));}}}
  writef(best,out+to_string(q));fprintf(stderr,"%d it%ld best%.3f\n",q,it,bv);});
 for(auto&t:T)t.join();}
