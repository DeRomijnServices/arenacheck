#define main sim_main
#include "sim.cpp"
#undef main
int main(int argc,char**argv){
 init();int count=atoi(argv[1]);setup(count,atoi(argv[2]));
 Design d(argv+3,argv+argc);configure(d);
 for(int j=0;j<10;j++){
 auto priority=[j](int p){
 int z=level[p],k=zone[p];int dist=100*k+z;
 switch(j){
 case 0:return 100*z+k;
 case 1:return dist;
 case 2:return z==0?1000+k:100*z+k;
 case 3:return -100*z+k;
 case 4:return -dist;
 case 5:return z?100*z+k:-k;
 case 6:return z*3+k;
 case 7:return (z==0? (k<3?k:15+k) : z*3+k*4);
 case 8:return (z==0? (k<3?k:15+k) : z*3+k*8);
 default:return z==0?k:100*k-z+100;
 }};
 sort(order.begin(),order.end(),[&](int a,int b){return priority(a)<priority(b);});
 int total=0;for(int i=0;i<count;i++)total+=play(sieges[i]);cout<<j<<" "<<total*1./count<<endl;
 }}
