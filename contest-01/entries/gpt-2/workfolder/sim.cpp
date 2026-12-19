#include <iostream>
#include <vector>
#include <algorithm>
#include <cmath>
#include <random>
#include <array>
#include <string>
#include <iomanip>
using namespace std;
using Mask=unsigned long long;
constexpr int N=576+9*64, CORE=N;
int zone[N],level[N],below[N],adj[N][6],idxy[N][2];
Mask bit[N];
int indexof(int x,int y,int z){
 if(x<0||x>=24||y<0||y>=24||z<0||z>=10)return N+1;
 if(!z)return x+24*y;
 if(x<8||x>=16||y<8||y>=16)return N+1;
 return 576+(z-1)*64+x-8+8*(y-8);
}
Mask coremask;
void init(){
 for(int z=0;z<10;z++)for(int x=0;x<24;x++)for(int y=0;y<24;y++){
 int p=indexof(x,y,z); if(p>=N)continue;
 int i=max(x-12,11-x),j=max(y-12,11-y);if(i<j)swap(i,j);
 zone[p]=i*(i+1)/2+j;level[p]=z;
 idxy[p][0]=x;idxy[p][1]=y;
 if(i<4)bit[p]=1ULL<<(x-8+8*(y-8));
 if(!i)coremask|=bit[p];
 below[p]=indexof(x,y,z-1);
 int a[]={indexof(x,y,z+1),indexof(x+1,y,z),indexof(x-1,y,z),indexof(x,y+1,z),indexof(x,y-1,z),below[p]};
 copy(a,a+6,adj[p]);
 }}
struct Shot{short path[60];int n=0,kind;};
struct Siege{vector<Shot> shots;};
vector<Siege> sieges;
mt19937 rng;
double rand01(){return rng()*(1./4294967296.);}
Shot generate(int kind){
 Shot s;s.kind=kind;
 double x=0,y=.5+23*rand01();if(rand01()<.5)x=24;if(rand01()<.5)swap(x,y);
 normal_distribution<double> norm(0,kind?2.4:1.6);
 double dx=12-x+(kind==2?1.8*rand01()-.9:norm(rng)),dy=12-y+(kind==2?1.8*rand01()-.9:norm(rng));
 double a=4*(3+6*rand01()-.75),b=a+.5,tmax=kind==2?1:(b+sqrt(b*b+2*a))/(2*a);
 double ts[80];int n=0;ts[n++]=0;ts[n++]=tmax;
 for(int k=1;k<24;k++){
 double t=(k-x)/dx;if(t>0&&t<tmax)ts[n++]=t;
 t=(k-y)/dy;if(t>0&&t<tmax)ts[n++]=t;
 }
 if(kind!=2)for(int k=1;k<10;k++){
 double d=b*b-4*a*(k-.5);if(d<=0)break;
 ts[n++]=(b-sqrt(d))/(2*a);ts[n++]=(b+sqrt(d))/(2*a);
 }
 sort(ts,ts+n);
 for(int k=1;k<n;k++){
 double t=(ts[k]+ts[k-1])/2;
 int p=indexof(floor(x+dx*t),floor(y+dy*t),kind==2?0:floor(.5+t*(b-a*t)));
 if(p>=N)continue;
 if(!zone[p]&&level[p]<2){s.path[s.n++]=CORE;break;}
 s.path[s.n++]=p;
 }
 return s;
}
constexpr int WAVES=22;
void setup(int count,int seed){
 rng.seed(seed);sieges.resize(count);
 for(auto &siege:sieges){
 auto& v=siege.shots;v.reserve(500);
 for(int w=1;w<=WAVES;w++){
 int start=v.size();
 for(int j=0;j<w+4;j++)v.push_back(generate(0));
 if(w%2==0){for(int j=0;j<w;j++)v.push_back(generate(1));shuffle(v.begin()+start,v.end(),rng);}
 if(w%3==0)for(int j=0;j<2;j++)v.push_back(generate(2));
 }}}
Mask expand(Mask m){return m|(m<<8)|(m>>8)|((m&0xfefefefefefefefeULL)>>1)|((m&0x7f7f7f7f7f7f7f7fULL)<<1);}
int cost[]={0,1,3,14},hp[]={0,30,80,240};
struct Fort{
 short health[N+2]={};unsigned char type[N+2]={};Mask cells[10]={coremask,coremask};
 int money=1000,core=100,top=0;
 void add(int p,int t){health[p]=hp[t];cells[level[p]]|=bit[p];money-=cost[t];}
 void lose(int p){health[p]=0;cells[level[p]]&=~bit[p];}
 void collapse(){
 Mask m0=cells[0],m1=m0,m2=m0;
 for(int z=1;z<=top;z++){
 Mask m=cells[z];m0&=m;
 if(m0==m){m2=m1=m;continue;}
 m1=(m1|expand(m0))&m;m2=(m2|expand(m1))&m;
 Mask gone=m^m2;cells[z]=m2;
 while(gone){int i=__builtin_ctzll(gone);health[576+(z-1)*64+i]=0;gone&=gone-1;}
 }}
 void burn(int p){
 int q[8]={p},n=1;lose(p);
 for(int i=0;i<n&&n<8;i++)for(int j:adj[q[i]])if(health[j]&&type[j]==1){lose(j);q[n++]=j;if(n==8)break;}
 collapse();
 }
};
using Design=vector<string>;
Fort base;
vector<int> order;
int deaths[24][3],cash[24],alive[24],hits[24][3],repairs[24],zones[10][78];
bool stats;
int play(const Siege& siege){
 Fort f=base;int k=0;
 for(int w=1;w<=WAVES;w++){
 if(stats){alive[w]++;cash[w]+=f.money;}
 int end=k+4+w+(w%2?0:w)+(w%3?0:2);
 for(;k<end;k++){
 const Shot&s=siege.shots[k];int dmg=s.kind==2?200+20*w:60+6*w;
 for(int j=0;j<s.n;j++){
 int p=s.path[j];if(p==CORE){
 if(s.kind==1)break;
 int h=s.kind==2?2:min(1,level[s.path[j-1]]);
 if(stats)hits[w][h]+=dmg;
 if((f.core-=dmg)<=0){if(stats)deaths[w][h]++;return w-1;}
 break;}
 int value=f.health[p];if(!value)continue;
 if(s.kind==1){if(f.type[p]==1)f.burn(p);break;}
 if(value>dmg){f.health[p]-=dmg;break;}
 f.lose(p);if(bit[p]&&level[p]<f.top)f.collapse();
 dmg-=value;if(!dmg)break;
 }}
 if(f.money)for(int p:order){
 if(f.health[p]||cost[f.type[p]]>f.money)continue;
 if(level[p]&&!(level[p]==2&&!zone[p])&&!f.health[below[p]])continue;
 f.add(p,f.type[p]);if(stats){repairs[w]+=cost[f.type[p]];zones[level[p]][zone[p]]+=cost[f.type[p]];}
 }
 }return WAVES;}
int configure(const Design&d){
 base=Fort();order.clear();
 for(int p=0;p<N;p++){
 int z=level[p],k=zone[p];if(z>=d.size()||k>=d[z].size())continue;
 int t=string(".wsi").find(d[z][k]);if(t<1||t>3)continue;
 base.type[p]=t;base.add(p,t);base.top=max(z,base.top);order.push_back(p);
 }
 stable_sort(order.begin(),order.end(),[](int a,int b){return level[a]*100+zone[a]<level[b]*100+zone[b];});
 return 1000-base.money;}
double score(const Design&d,int count){
 int c=configure(d);if(c>1000)return -1;
 int total=0;for(int i=0;i<count;i++)total+=play(sieges[i]);return total*1./count;}
void report(Design d,int count){
 cout<<score(d,count)<<" "<<1000-base.money<<" ";for(auto s:d)cout<<s<<" ";cout<<endl;
 if(stats){
 for(int i=1;i<=WAVES&&alive[i];i++){
 cout<<i<<" survive "<<alive[i]<<" money "<<cash[i]/alive[i]<<" repair "<<repairs[i]/alive[i]<<" kills ";
 for(int j=0;j<3;j++)cout<<deaths[i][j]<<" ";
 cout<<"damage ";for(int j=0;j<3;j++)cout<<hits[i][j]*1./alive[i]<<" ";cout<<endl;}
 for(int z=0;z<d.size();z++){for(int k=0;k<d[z].size();k++)cout<<zones[z][k]*1./count<<" ";cout<<endl;}
 }}
int main(int argc,char**argv){
 init();int count=atoi(argv[1]);setup(count,atoi(argv[2]));stats=true;Design d(argv+3,argv+argc);report(d,count);
}
