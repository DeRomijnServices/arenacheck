#define main sim_main
#include "farbase.cpp"
#undef main
int main(int argc,char**argv){
 init();int count=atoi(argv[1]);setup(count,atoi(argv[2]));
 for(string g:{".issssssssssw",".issssssssssw..w",".issssssswssw.ww",".issssssswssw..w",".issssssssss...w",".issssssssssw..ww",".issssssssssw...w"}){
 for(string a:{".ssw"})for(string b:{"sssss","ssssss"})for(string c:{"sssss"})for(string d:{"sss","ssss"}){
 Design des={g,a,b,c,d};
 report(des,count);
 }}}
