// usage: s opt seed secs sym(1/0) ntrain out [in] [T0] | s eval in n seed [show]
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <set>
#include <map>
#include <random>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <chrono>
using namespace std; typedef unsigned __int128 U;
const int N=10,O=7,C=N*N,H=10; // box x,y 7..16
const int COST[4]={0,1,3,14},STR[4]={0,30,80,240};
#define B(i) ((U)1<<(i))
U LF,RT,CORE;
struct Shot{int type,off,len;bool core;};
struct Siege{vector<Shot> w[41];vector<short> cells;};
mt19937_64 R;
double u(){return uniform_real_distribution<double>(0,1)(R);}
void edge(double&x,double&y){int e=R()%4;double p=.5+23*u();if(e==0)x=0,y=p;else if(e==1)x=24,y=p;else if(e==2)x=p,y=0;else x=p,y=24;}
bool isc(int x,int y,int z){return z<2&&(x==11||x==12)&&(y==11||y==12);}
Siege gen(int T){Siege S;
 for(int n=1;n<=T;n++){vector<int> ty(4+n,0);if(n%2==0)for(int i=0;i<n;i++)ty.push_back(1);shuffle(ty.begin(),ty.end(),R);if(n%3==0){ty.push_back(2);ty.push_back(2);}
 for(int t:ty){double sx,sy,tx,ty2,h=0;edge(sx,sy);double b=0,c=0,z0=.5;
  if(t<2){h=3+6*u();double sd=t?2.4:1.6;normal_distribution<double> g(0,sd);tx=12+g(R);ty2=12+g(R);b=4*h-2.5;c=3-4*h;}
  else{tx=11.1+1.8*u();ty2=11.1+1.8*u();}
  double te=t<2?(-b-sqrt(b*b-4*c*z0))/(2*c):1;vector<double> ts={0,te};
  for(int k=0;k<=24;k++){double a=(k-sx)/(tx-sx);if(a>0&&a<te)ts.push_back(a);a=(k-sy)/(ty2-sy);if(a>0&&a<te)ts.push_back(a);}
  if(t<2)for(int k=0;k<=10;k++){double D=b*b-4*c*(z0-k);if(D<0)continue;D=sqrt(D);for(double s:{-1.,1.}){double a=(-b+s*D)/(2*c);if(a>0&&a<te)ts.push_back(a);}}
  sort(ts.begin(),ts.end());Shot s{t,(int)S.cells.size(),0,false};
  for(size_t i=0;i+1<ts.size();i++){if(ts[i+1]-ts[i]<1e-12)continue;double m=(ts[i]+ts[i+1])/2;int x=floor(sx+m*(tx-sx)),y=floor(sy+m*(ty2-sy)),z=floor(z0+b*m+c*m*m);
   if(isc(x,y,z)){s.core=true;break;}
   if(x>=O&&x<O+N&&y>=O&&y<O+N&&z>=0&&z<H)S.cells.push_back(z*C+(y-O)*N+x-O);}
  s.len=S.cells.size()-s.off;if(s.len||s.core)S.w[n].push_back(s);}}
 return S;}
inline U nb(U a){return (a&~RT)<<1|(a&~LF)>>1|a<<N|a>>N;}
struct Des{unsigned char t[H*C];vector<short> ord;int cost;};
struct St{U b[H],s0[H],s1[H],s2[H];short hp[H*C];
 void sup(int z){U ALL=(B(C)-1);for(;z<H;z++){U p0,p1,p2;if(!z)p0=ALL,p1=p2=0;else{p0=s0[z-1];p1=s1[z-1];p2=s2[z-1];if(z==2)p0|=CORE;}
  U q0=b[z]&p0,q1=b[z]&(p1|nb(q0)),q2=b[z]&(p2|nb(q1));s0[z]=q0;s1[z]=q1;s2[z]=q2;b[z]=q0|q1|q2;}}
 bool has(int c){return b[c/C]>>(c%C)&1;}
};
int MAXW=40;
double sim(const Des&d,const Siege&S,int*iw=0,int*left=0){St s;memset(s.b,0,sizeof s.b);for(int c:d.ord){s.b[c/C]|=B(c%C);s.hp[c]=STR[d.t[c]];}s.sup(0);
 int money=1000-d.cost,core=100;
 for(int n=1;n<=MAXW;n++){int i=0;for(auto&h:S.w[n]){i++;const short*p=&S.cells[h.off];
   if(h.type==1){for(int k=0;k<h.len;k++)if(s.has(p[k])){int c=p[k];if(d.t[c]!=1)break;short q[8];int qn=1;q[0]=c;s.b[c/C]&=~B(c%C);int mz=c/C;
      for(int a=0;a<qn&&qn<8;a++){int e=q[a],z=e/C,r=e%C,x=r%N,y=r/N;auto tr=[&](bool ok,int f){if(ok&&qn<8&&s.has(f)&&d.t[f]==1){q[qn++]=f;s.b[f/C]&=~B(f%C);mz=min(mz,f/C);}};
       tr(z<H-1,e+C);tr(x<N-1,e+1);tr(x>0,e-1);tr(y<N-1,e+N);tr(y>0,e-N);tr(z>0,e-C);}
      s.sup(mz);break;}
    continue;}
   int dm=h.type?200+20*n:60+6*n;
   for(int k=0;k<h.len&&dm>0;k++){int c=p[k];if(!s.has(c))continue;if(s.hp[c]>dm){s.hp[c]-=dm;dm=0;}else{dm-=s.hp[c];s.b[c/C]&=~B(c%C);s.sup(c/C);}}
   if(dm>0&&h.core){core-=dm;if(core<=0){if(iw)*iw=n-1;if(left)*left=money;return n-1+(double)i/(S.w[n].size()+1);}}}
  for(int c:d.ord){if(s.has(c))continue;int k=COST[d.t[c]];if(k>money)continue;int z=c/C,r=c%C;if(z==0||(z==2&&(CORE>>r&1))||s.has(c-C)){money-=k;s.b[z]|=B(r);s.hp[c]=STR[d.t[c]];}}
  s.sup(0);}
 if(iw)*iw=MAXW;return MAXW;}
struct G{unsigned char t[H*C];float p[H*C];};
vector<vector<int>> orb;bool sym;
bool build(const G&g,Des&d){memcpy(d.t,g.t,sizeof g.t);d.ord.clear();d.cost=0;St s;memset(s.b,0,sizeof s.b);for(int c=0;c<H*C;c++)if(g.t[c]){d.ord.push_back(c);d.cost+=COST[g.t[c]];s.b[c/C]|=B(c%C);}
 if(d.cost>1000)return false;U o[H];memcpy(o,s.b,sizeof o);s.sup(0);if(memcmp(o,s.b,sizeof o))return false;
 stable_sort(d.ord.begin(),d.ord.end(),[&](int a,int b){return g.p[a]<g.p[b];});return true;}
void save(const Des&d,string f){ofstream o(f);o<<"{\"blocks\": [\n";bool a=0;const char*nm[]={"","wood","stone","iron"};for(int c:d.ord){if(a)o<<",\n";a=1;o<<"{\"x\": "<<c%C%N+O<<", \"y\": "<<c%C/N+O<<", \"z\": "<<c/C<<", \"type\": \""<<nm[d.t[c]]<<"\"}";}o<<"]}\n";}
bool load(G&g,string f){ifstream i(f);if(!i)return false;memset(&g,0,sizeof g);string l;int k=0;while(getline(i,l)){int x,y,z;char t[20];auto q=l.find("{\"x\"");if(q==string::npos)continue;if(sscanf(l.c_str()+q,"{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%[a-z]",&x,&y,&z,t)==4){int c=z*C+(y-O)*N+x-O;g.t[c]=t[0]=='w'?1:t[0]=='s'?2:3;g.p[c]=k++*.02;}}return true;}
void show(const Des&d){for(int y=0;y<N;y++){for(int z=0;z<H;z++){for(int x=0;x<N;x++)putchar(isc(x+O,y+O,z)?'#':".wSI"[d.t[z*C+y*N+x]]);putchar(' ');}puts("");}}
int main(int a,char**v){for(int y=0;y<N;y++)LF|=B(y*N),RT|=B(y*N+N-1);for(int x=4;x<6;x++)for(int y=4;y<6;y++)CORE|=B(y*N+x);
 string m=v[1];
 if(m=="eval"){G g;load(g,v[2]);int n=atoi(v[3]);R.seed(atoi(v[4]));Des d;bool ok=build(g,d);double s=0,q=0,f=0,l=0;map<int,int> hi;for(int i=0;i<n;i++){Siege S=gen(40);int w,le=0;f+=sim(d,S,&w,&le);s+=w;q+=w*w;l+=le;hi[w]++;}s/=n;printf("%s ok%d cost %d score %.3f sd %.2f frac %.3f left %.0f\n",v[2],ok,d.cost,s,sqrt(q/n-s*s),f/n,l/n);if(a>5){show(d);for(auto&h:hi)printf("%d:%d ",h.first,h.second);puts("");}return 0;}
 int seed=atoi(v[2]);double secs=atof(v[3]);sym=atoi(v[4]);int nt=atoi(v[5]);string out=v[6];double T0=a>8?atof(v[8]):.4;R.seed(777+seed);vector<Siege> S;for(int i=0;i<nt;i++)S.push_back(gen(40));
 {set<vector<int>> o;for(int z=0;z<H;z++)for(int y=0;y<N;y++)for(int x=0;x<N;x++){if(isc(x+O,y+O,z))continue;set<int> q;int X=x,Y=y;for(int k=0;k<(sym?4:1);k++){q.insert(z*C+Y*N+X);if(sym)q.insert(z*C+X*N+Y);int t=X;X=N-1-Y;Y=t;}o.insert(vector<int>(q.begin(),q.end()));}orb.assign(o.begin(),o.end());}
 vector<int> oi(H*C,-1);for(size_t i=0;i<orb.size();i++)for(int c:orb[i])oi[c]=i;
 G g;if(a<=7||!load(g,v[7])){memset(&g,0,sizeof g);double r1=2+1.2*u(),hh=3+2*u();int ty=1+R()%2;for(int c=0;c<H*C;c++){int z=c/C,x=c%C%N,y=c%C/N;double r=hypot(x-4.5,y-4.5);g.p[c]=z*.7+r+.01*u();if(!isc(x+O,y+O,z)&&r<r1+.5&&z<hh)g.t[c]=ty;}}
 else for(int c=0;c<H*C;c++)if(!g.t[c])g.p[c]=20*u();
 if(sym)for(auto&o:orb)for(int c:o)g.p[c]=g.p[o[0]];
 Des d;if(!build(g,d)){puts("bad init");}
 vector<double> cur(nt),nw(nt);double cs=0;for(int i=0;i<nt;i++)cs+=cur[i]=sim(d,S[i]);G best=g;double bs=cs;
 auto t0=chrono::steady_clock::now();long it=0;double fr=0;
 while((fr=chrono::duration<double>(chrono::steady_clock::now()-t0).count()/secs)<1){it++;double T=T0*pow(.03,fr);G h=g;int k=1+(R()%3==0)+(R()%6==0);
  while(k--){int r=R()%10;int i=R()%orb.size();
   auto near=[&](int i){for(int t=0;t<200;t++){int c=orb[i][0],z=c/C;if(h.t[c]||(z&&h.t[c-C])||(z==0)||(z==2&&(CORE>>(c%C)&1)))return i;i=(int)(R()%orb.size());}return i;};
   i=near(i);
   if(r<5){int t=R()%4;for(int c:orb[i])h.t[c]=t;}
   else if(r<7){int c=orb[i][R()%orb[i].size()];int f=c+(R()%2?(R()%2?C:-C):(R()%2?(R()%2?1:-1):(R()%2?N:-N)));if(f<0||f>=H*C||oi[f]<0)continue;int j=oi[f],ti=h.t[orb[i][0]],tj=h.t[orb[j][0]];for(int c:orb[i])h.t[c]=tj;for(int c:orb[j])h.t[c]=ti;}
   else if(r<9){float p=(R()%3)?h.p[orb[i][0]]+(u()-.5)*4:h.p[orb[near(R()%orb.size())][0]]+.005;for(int c:orb[i])h.p[c]=p;}
   else{int c0=orb[i][0]%C,t=R()%4;int z1=R()%H;for(int z=0;z<H;z++){int o=oi[z*C+c0];if(o<0)continue;bool r1=R()%2,r2=u()<.7;for(int c:orb[o]){if(z<=z1){if(!h.t[c]||r1)h.t[c]=t?t:h.t[c];}else if(r2)h.t[c]=0;}}}}
  Des e;if(!build(h,e))continue;double thr=T*log(u()+1e-12);double sn=0,sc=0,sq=0;bool ok=true;
  for(int i=0;i<nt;i++){nw[i]=sim(e,S[i]);sn+=nw[i];double q=nw[i]-cur[i];sc+=q;sq+=q*q;if(i%8==7&&i+1<nt){double n=i+1,mu=sc/n,se=sqrt(max(sq/n-mu*mu,.01)/n);if(mu+2.2*se<thr){ok=false;break;}}}
  if(!ok||(sn-cs)/nt<thr)continue;g=h;cur=nw;cs=sn;if(cs>bs){bs=cs;best=g;}}
 build(best,d);save(d,out);printf("%s it %ld train %.3f cost %d\n",out.c_str(),it,bs/nt,d.cost);}
