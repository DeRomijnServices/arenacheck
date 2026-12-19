#define main sim_main
#include "sim.cpp"
#undef main
#include <set>
int index2[N],sizes[]={26,14,14,12,10,6};
using Plan=string;
int offset[7];
int rr(int n){return rng()%n;}
void prepare(){
 for(int i=1;i<=6;i++)offset[i]=offset[i-1]+sizes[i-1];
 for(int p=0;p<N;p++){
 int x=idxy[p][0]-12,y=idxy[p][1]-12;
 while(x<0||y<0){int t=x;x=-1-y;y=t;}
 int i=max(x,y),k=i*i+(x==i?y:2*i-x);
 index2[p]=level[p]<6&&k<sizes[level[p]]?offset[level[p]]+k:-1;
 if(index2[p]>=0&&(!zone[p]&&level[p]<2))index2[p]=-1;
 }}
void config(Plan& d){
 base=Fort();order.clear();
 for(int p=0;p<N;p++){
 int k=index2[p];if(k<0||d[k]=='.')continue;
 int t=d[k]=='i'?3:d[k]=='s'?2:1;
 base.type[p]=t;base.add(p,t);base.top=max(level[p],base.top);order.push_back(p);}
 base.collapse();
 for(int p:order)if(!base.health[p])d[index2[p]]='.';
 }
void priority(){
 stable_sort(order.begin(),order.end(),[](int a,int b){return zone[a]*10+level[a]<zone[b]*10+level[b];});}
Plan convert(Design d){
 Plan s(offset[6],'.');configure(d);for(int p:order)if(index2[p]>=0)s[index2[p]]=".wsi"[base.type[p]];return s;}
Plan mutate(Plan d){
 int n=rr(4)==0?rr(5)+1:1;
 while(n--){
 int z=rr(3)==0?0:rr(5)+(rr(7)==0?1:0);
 int k=(z<2)+rr(sizes[z]-(z<2));
 char &c=d[offset[z]+k];
 char old=c;
 while(old==c)c=string("...wwwssssssi")[rr(13)];
 if(c!='.'&&rr(4)==0)for(int i=z-1;i>=0&&!(i<2&&!k)&&d[offset[i]+k]=='.';i--)d[offset[i]+k]='s';
 }
 return d;
}
double result(Plan d,int count){
 config(d);priority();
 int total=0;for(int i=0;i<count;i++)total+=play(sieges[i]);return total*1./count;}
void display(Plan d,int count){
 cout<<result(d,count)<<" "<<1000-base.money;for(int i=0;i<6;i++)cout<<" "<<d.substr(offset[i],sizes[i]);cout<<endl;}
int main(int argc,char**argv){
 init();prepare();int count=atoi(argv[1]);setup(count,atoi(argv[2]));
 vector<Plan> pool={convert(Design(argv+3,argv+argc))};
 display(pool[0],count);
 for(int g=0;g<180;g++){
 set<Plan> pop(pool.begin(),pool.end());
 while(pop.size()<100){
 Plan d=pool[rr(pool.size())];
 if(rr(3)==0){auto&e=pool[rr(pool.size())];for(int i=0;i<offset[6];i++)if(rr(2))d[i]=e[i];}
 d=mutate(d);config(d);if(base.money>=255)pop.insert(d);
 }
 shuffle(sieges.begin(),sieges.end(),rng);
 vector<pair<double,Plan>> ranks;
 for(auto& d:pop)ranks.emplace_back(-result(d,200+g),d);
 sort(ranks.begin(),ranks.end());ranks.resize(30);
 for(auto&e:ranks)e.first=-result(e.second,900+g*3);
 sort(ranks.begin(),ranks.end());
 pool.clear();for(int i=0;i<18;i++)pool.push_back(ranks[i].second);
 if(g%4==0||g==179){cout<<g<<" ";display(pool[0],count);}
 }
 for(auto&d:pool)display(d,count);
}
