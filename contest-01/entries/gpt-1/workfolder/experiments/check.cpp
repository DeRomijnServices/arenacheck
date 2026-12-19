#include <iostream>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>
#include <string>
using namespace std;
constexpr int Y=26,Z=676,N=Z*12;
int id(int x,int y,int z){return 1+x+(1+y)*Y+(1+z)*Z;}
int X(int i){return i%Y-1;}
int H(int i){return i/Z-1;}
int B(int i){return i%Z/Y-1;}
bool core(int i){return H(i)<2 && abs(X(i)-11.5)<1 && abs(B(i)-11.5)<1;}
int dirs[]={Z,1,-1,Y,-Y,-Z};
mt19937 g(4593);
double u(){return generate_canonical<double,32>(g);}
normal_distribution<double> gauss;
struct Shot{
 vector<short> p;
 int type,damage;
 Shot(int t,int n):type(t),damage(t==2?200+20*n:60+6*n){
 double x=0,y=.5+23*u();
 if(u()<.5)x=24;
 if(u()<.5)swap(x,y);
 double dx=12-x+(t==2?1.8*u()-.9:gauss(g)*(t?2.4:1.6));
 double dy=12-y+(t==2?1.8*u()-.9:gauss(g)*(t?2.4:1.6));
 double a=4*(3+6*u()-.75),b=a+.5;
 double end=t==2?1:(b+sqrt(b*b+2*a))/(2*a);
 vector<double> times={0,end};
 for(int k=0;k<=24;k++){
 for(double f:{(k-x)/dx,(k-y)/dy})if(f>0&&f<end)times.push_back(f);
 if(t!=2&&k>=1&&k<=10&&b*b>=4*a*(k-.5)){
 double d=sqrt(b*b-4*a*(k-.5));
 times.push_back((b-d)/(2*a));times.push_back((b+d)/(2*a));}}
 sort(times.begin(),times.end());
 for(int k=1;k<times.size();k++){
 double f=(times[k-1]+times[k])/2;
 int xx=floor(x+dx*f),yy=floor(y+dy*f),z=t==2?0:floor(.5+f*(b-a*f));
 if(xx<0||xx>=24||yy<0||yy>=24||z<0||z>=10)continue;
 int i=id(xx,yy,z);
 p.push_back(i);if(core(i))break;}
 }
};
using Game=vector<vector<Shot>>;
Game generate(){
 Game r;
 for(int n=1;n<=16;n++){
 vector<Shot> v;
 for(int k=0;k<n+4;k++)v.emplace_back(0,n);
 if(n%2==0)for(int k=0;k<n;k++)v.emplace_back(1,n);
 shuffle(v.begin(),v.end(),g);
 if(n%3==0)for(int k=0;k<2;k++)v.emplace_back(2,n);
 r.push_back(move(v));}
 return r;
}
int price[]={0,1,3,14},hp[]={0,30,80,240};
int typ[N],life[N],distn[N],cost;
vector<int> blocks;
void setup(string s){
 fill(typ,typ+N,0);blocks.clear();cost=0;
 int j=0;
 for(int z=0;z<10;z++)for(int x=0;x<24;x++)for(int y=0;y<24;y++){
 int i=id(x,y,z),t=s[j++]-'0';
 if(t){blocks.push_back(i);typ[i]=t;cost+=price[t];}}
}
void update(int i){
 if(!life[i])return;
 int d=H(i)==0||core(i-Z)?0:distn[i-Z];
 for(int j:{1,-1,Y,-Y})d=min(d,distn[i+j]+1);
 if(d>=3){life[i]=0;d=3;}
 if(d!=distn[i]){
 distn[i]=d;
 for(int j:{Z,1,-1,Y,-Y})update(i+j);}
}
void kill(int i){
 life[i]=0;distn[i]=3;
 for(int j:{Z,1,-1,Y,-Y})update(i+j);
}
int dead[25][3],hits[25][3],repair[25],loss[25];
int play(const Game& game){
 fill(distn,distn+N,3);fill(life,life+N,0);
 for(int i:blocks){life[i]=hp[typ[i]];distn[i]=0;}
 for(int j=0;j<3;j++)for(int i:blocks)if(H(i)&&!core(i-Z))distn[i]=min({distn[i-Z],distn[i+1]+1,distn[i-1]+1,distn[i+Y]+1,distn[i-Y]+1});
 int money=1000-cost,health=100,n=0;
 for(auto& wave:game){
 for(auto& s:wave){
 int d=s.damage;
 for(int i:s.p){
 if(core(i)){
 if(s.type!=1){health-=d;hits[n][s.type]++;loss[n]+=d;
 if(health<=0){dead[n][s.type]++;return n;}}
 break;}
 if(!life[i])continue;
 if(s.type==1){
 if(typ[i]==1){
 int q[8]={i},sz=1;
 for(int h=0;h<sz&&sz<8;h++)for(int j:dirs){
 int k=q[h]+j;if(typ[k]==1&&life[k]&&find(q,q+sz,k)==q+sz){q[sz++]=k;if(sz==8)break;}}
 for(int h=0;h<sz;h++)kill(q[h]);}
 break;}
 int l=life[i];life[i]-=d;d-=l;
 if(life[i]<=0)kill(i);
 if(d<=0)break;
 }}
 if(money>0)for(int i:blocks)if(!life[i]&&money>=price[typ[i]]&&(!H(i)||core(i-Z)||life[i-Z])){
 money-=price[typ[i]];life[i]=hp[typ[i]];distn[i]=3;update(i);}
 repair[n]+=money;n++;
 }
 return n;
}
int priority(int i,int k){int z=H(i),a=abs(X(i)-11.5),b=abs(B(i)-11.5),r=a+b;switch(k){case 0:return z;case 1:return r+max(0,z-1);case 2:return (z==0?100:0)+r+z;case 3:return r+2*z;case 4:return z==0?-r:z;case 5:return z==0?0:10+r+z;case 6:return z==0?100+10*r:z;case 7:return z==0&&r>2?100:r+z;case 8:return z==0?100-r:r+z;case 9:return z==0?10:10-z;default:return -z;}}
int main(int argc,char**argv){
 int count=atoi(argv[1]);vector<Game> games;
 for(int j=0;j<count;j++)games.push_back(generate());
 string s;int m;
 while(cin>>m>>s){
 for(int k=0;k<11;k++){setup(s);stable_sort(blocks.begin(),blocks.end(),[k](int a,int b){return priority(a,k)<priority(b,k);});double sum=0;
 for(int j=0;j<m;j++)sum+=play(games[j]);
 cout<<sum/m<<" "<<cost<<endl;
 }if(argc>2)for(int j=0;j<18;j++)cerr<<j+1<<" dead "<<dead[j][0]<<" "<<dead[j][2]<<" hits "<<hits[j][0]<<" "<<hits[j][2]<<" money "<<repair[j]/m<<endl;
 }
}
