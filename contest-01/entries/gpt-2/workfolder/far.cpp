#define main sim_main
#include "farbase.cpp"
#undef main
#include <set>
int sizes[]={36,9,9,9,6,6,6};
Design fix(Design d){
 d.resize(7);for(int z=0;z<7;z++)d[z].resize(sizes[z],'.');
 configure(d);base.collapse();for(int p:order)if(!base.health[p])d[level[p]][zone[p]]='.';
 return d;
}
int rr(int n){return rng()%n;}
Design mutate(Design d){
 int n=1+(rr(3)==0?rr(5):0);
 while(n--){
 int z=rr(2)==0?0:rr(5)+(rr(8)==0?2:0);
 int k=(z<2)+rr(sizes[z]-(z<2));
 if(rr(3)==0)k=(z<2)+rr(3-(z<2));
 char &c=d[z][k];
 char old=c;
 while(old==c)c=string("...wsssssi")[rr(10)];
 if(c!='.'&&rr(3)==0)for(int i=z-1;i>=0&&!(i<2&&!k)&&d[i][k]=='.';i--)d[i][k]='s';
 }
 return fix(d);
}
int main(int argc,char**argv){
 init();int count=atoi(argv[1]);setup(count,atoi(argv[2]));
 vector<Design> pool={fix(Design(argv+3,argv+argc))};
 for(int g=0;g<160;g++){
 set<Design> pop(pool.begin(),pool.end());
 while(pop.size()<90){
 Design d=pool[rr(pool.size())];
 if(rr(4)==0){auto&e=pool[rr(pool.size())];for(int z=0;z<7;z++)if(rr(2))d[z]=e[z];}
 d=mutate(d);if(configure(d)<780)pop.insert(d);
 }
 shuffle(sieges.begin(),sieges.end(),rng);
 vector<pair<double,Design>> ranks;
 for(auto& d:pop)ranks.emplace_back(-score(d,240+g),d);
 sort(ranks.begin(),ranks.end());ranks.resize(24);
 for(auto&e:ranks)e.first=-score(e.second,750+g*2);
 sort(ranks.begin(),ranks.end());
 pool.clear();for(int i=0;i<14;i++)pool.push_back(ranks[i].second);
 if(g%5==0||g==159){cout<<g<<" ";report(pool[0],count);}
 }
 for(auto&d:pool)report(d,count);
}
