#define main sim_main
#include "farbase.cpp"
#undef main
int main(int argc,char**argv){
 init();int count=atoi(argv[1]);setup(count,atoi(argv[2]));
 for(string g:{".issssssssss",".issssssswss",".isssssss.ss",".isssssssssss",".issssssssssw",".issssssssss..w",".issssssssssw.w"}){
 for(string a:{".sss",".ssw"})for(string b:{"sssss","ssssss"})for(string c:{"sssss","ssssss"})for(string d:{"sss","ssss","sssw"}){
 Design des={g,a,b,c,d};
 report(des,count);
 }}}
