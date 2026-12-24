#include <vector>
#include <string>
#include <random>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <chrono>
using namespace std;
typedef uint16_t u16; typedef uint32_t u32;
const int NW=26; const int COST[4]={0,1,3,14}, HP[4]={0,30,80,240};
inline int id(int x,int y,int z){return z*576+y*24+x;}
inline bool isCore(int x,int y,int z){return z<2&&(x==11||x==12)&&(y==11||y==12);}
struct Shot{int kind,off,len;}; // 0 boulder 1 fire 2 ram ; core marker 60000
struct Siege{vector<Shot> s[NW+1];vector<u16> c;};
typedef mt19937_64 R;
inline double U(R&r){return (r()>>11)*(1.0/9007199254740992.0);}
void edge(R&r,double&x,double&y){int e=r()%4;double p=.5+23*U(r);if(e==0)x=0,y=p;else if(e==1)x=24,y=p;else if(e==2)x=p,y=0;else x=p,y=24;}
Shot arc(Siege&S,R&r,double sd){double x0,y0;edge(r,x0,y0);double h=3+6*U(r);normal_distribution<double>N(0,sd);double tx=12+N(r),ty=12+N(r);
 double a=4*h-1.5-1, b; /* z=.5+a s+b s^2; a+b=.5; a/2+b/4=h-.5 */ a=4*(h-.5)-.5;b=.5-a;
 double dx=tx-x0,dy=ty-y0;double end=(-a-sqrt(a*a-4*b*.5))/(2*b);
 vector<double>t{0,end};
 for(int i=0;i<=24;i++){double q=(i-x0)/dx;if(q>0&&q<end)t.push_back(q);q=(i-y0)/dy;if(q>0&&q<end)t.push_back(q);}
 for(int k=1;k<=10;k++){double D=a*a-4*b*(.5-k);if(D<=0)continue;D=sqrt(D);for(double q:{(-a-D)/(2*b),(-a+D)/(2*b)})if(q>0&&q<end)t.push_back(q);}
 sort(t.begin(),t.end());Shot s;s.off=S.c.size();
 for(size_t i=0;i+1<t.size();i++){double m=(t[i]+t[i+1])/2;int x=floor(x0+dx*m),y=floor(y0+dy*m),z=floor(.5+a*m+b*m*m);if(x<0||y<0||x>23||y>23||z<0||z>9)continue;if(isCore(x,y,z)){S.c.push_back(60000);break;}S.c.push_back(id(x,y,z));}
 s.len=S.c.size()-s.off;return s;}
Shot ram(Siege&S,R&r){double x0,y0;edge(r,x0,y0);double dx=11.1+1.8*U(r)-x0,dy=11.1+1.8*U(r)-y0;vector<double>t{0,1};
 for(int i=0;i<=24;i++){double q=(i-x0)/dx;if(q>0&&q<1)t.push_back(q);q=(i-y0)/dy;if(q>0&&q<1)t.push_back(q);}
 sort(t.begin(),t.end());Shot s;s.kind=2;s.off=S.c.size();
 for(size_t i=0;i+1<t.size();i++){double m=(t[i]+t[i+1])/2;int x=floor(x0+dx*m),y=floor(y0+dy*m);if(x<0||y<0||x>23||y>23)continue;if(isCore(x,y,0)){S.c.push_back(60000);break;}S.c.push_back(id(x,y,0));}
 s.len=S.c.size()-s.off;return s;}
Siege gen(uint64_t seed){R r(seed*7919+13);Siege S;for(int n=1;n<=NW;n++){auto&v=S.s[n];for(int i=0;i<4+n;i++){Shot s=arc(S,r,1.6);s.kind=0;v.push_back(s);}if(n%2==0)for(int i=0;i<n;i++){Shot s=arc(S,r,2.4);s.kind=1;v.push_back(s);}shuffle(v.begin(),v.end(),r);if(n%3==0)for(int i=0;i<2;i++)v.push_back(ram(S,r));}return S;}
struct Lay{u32 r[24];};
struct Blk{int c,t;};
struct Fort{
 int16_t hp[5760];uint8_t ty[5760];Lay o[10],s0[10],s1[10],s2[10];
 void clear(){memset(this,0,sizeof *this);}
 void set(int c,int t){hp[c]=HP[t];ty[c]=t;o[c/576].r[c%576/24]|=1u<<(c%24);}
 void del(int c){hp[c]=0;ty[c]=0;o[c/576].r[c%576/24]&=~(1u<<(c%24));}
 static void nb(const Lay&a,u32*n){u32 p[26];p[0]=p[25]=0;memcpy(p+1,a.r,96);for(int i=0;i<24;i++)n[i]=p[i]|p[i+1]|p[i+2]|(p[i+1]<<1)|(p[i+1]>>1);}
 // recompute from layer z; returns whether unsupported exist (removes them)
 int fix(int z0,bool rem=true,bool full=false){int bad=0;for(int z=z0;z<10;z++){Lay a,b,c;u32 n[24];u32 ch=0,un=0;
   for(int i=0;i<24;i++){u32 g=z?s0[z-1].r[i]:~0u;if(z==2&&(i==11||i==12))g|=3u<<11;a.r[i]=o[z].r[i]&g;}
   nb(a,n);for(int i=0;i<24;i++)b.r[i]=o[z].r[i]&(n[i]|(z?s1[z-1].r[i]:0));
   nb(b,n);for(int i=0;i<24;i++){c.r[i]=o[z].r[i]&(n[i]|(z?s2[z-1].r[i]:0));}
   for(int i=0;i<24;i++){un|=o[z].r[i]&~c.r[i];ch|=(a.r[i]^s0[z].r[i])|(b.r[i]^s1[z].r[i])|(c.r[i]^s2[z].r[i]);}
   s0[z]=a;s1[z]=b;s2[z]=c;
   if(un){bad=1;if(rem)for(int i=0;i<24;i++){u32 m=o[z].r[i]&~c.r[i];while(m){int x=__builtin_ctz(m);m&=m-1;del(id(x,i,z));}}}
   if(!ch&&!full)break;}
  return bad;}
};
struct Res{double w,f;int cause;};
// L ordered list
Res run(const Fort&init,const vector<Blk>&L,int money,const Siege&S,int*lastmoney=0){
 static thread_local Fort F;F=init;int core=100;
 for(int n=1;n<=NW;n++){auto&v=S.s[n];
  for(size_t k=0;k<v.size();k++){const Shot&s=v[k];const u16*p=&S.c[s.off];
   if(s.kind==1){for(int i=0;i<s.len;i++){int c=p[i];if(c==60000)break;if(!F.ty[c])continue;if(F.ty[c]!=1)break;
      int q[8],h=0,t=0;q[t++]=c;auto in=[&](int e){for(int j=0;j<t;j++)if(q[j]==e)return true;return false;};
      while(h<t&&t<8){int u=q[h++];int x=u%24,y=u%576/24,z=u/576;auto go=[&](bool ok,int e){if(ok&&t<8&&F.ty[e]==1&&!in(e))q[t++]=e;};
        go(z<9,u+576);go(x<23,u+1);go(x>0,u-1);go(y<23,u+24);go(y>0,u-24);go(z>0,u-576);}
      int mz=9;for(int j=0;j<t;j++){F.del(q[j]);mz=min(mz,q[j]/576);}F.fix(mz,true,true);break;}
    continue;}
   int d=s.kind==0?60+6*n:200+20*n;
   for(int i=0;i<s.len;i++){int c=p[i];if(c==60000){core-=d;if(core<=0){if(lastmoney)*lastmoney=money;return{n-1.0,(double)k/v.size(),s.kind};}break;}
    if(!F.ty[c])continue;if(F.hp[c]>d){F.hp[c]-=d;break;}d-=F.hp[c];F.del(c);F.fix(c/576);if(d<=0)break;}
  }
  int mz=10;for(auto&b:L)if(!F.ty[b.c]&&COST[b.t]<=money){int c=b.c;int z=c/576;bool ok=z==0||F.ty[c-576]||(z==2&&isCore(c%24,c%576/24,1));if(ok){money-=COST[b.t];F.set(c,b.t);mz=min(mz,z);}}
  if(mz<10)F.fix(mz,true,true);
 }
 return{(double)NW,0,3};}
