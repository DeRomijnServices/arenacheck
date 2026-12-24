#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// Reuse exact sim.cpp logic and print wave-by-wave averages over 300 sieges!
struct BlockSpec { int x, y, z, type; };
static inline int block_cost(int t) { return t == 1 ? 1 : (t == 2 ? 3 : 14); }
static inline int block_max_hp(int t) { return t == 1 ? 30 : (t == 2 ? 80 : 240); }
static inline int idx3(int x, int y, int z) { return (z * 24 + y) * 24 + x; }
static inline bool in_grid(int x, int y, int z) { return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10; }
static inline bool is_core(int x, int y, int z) { return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1); }
static inline bool is_top_of_core(int x, int y, int z) { return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12); }

bool load_fort(const std::string& path, std::vector<BlockSpec>& out) {
    std::ifstream f(path); std::stringstream ss; ss << f.rdbuf(); std::string s = ss.str();
    size_t pos = s.find('[');
    while (true) {
        size_t ob = s.find('{', pos); if (ob == std::string::npos) break;
        size_t cb = s.find('}', ob); std::string item = s.substr(ob, cb - ob + 1);
        auto gi = [&](const std::string& k) {
            size_t p = item.find(':', item.find("\"" + k + "\"")) + 1;
            while (item[p] == ' ') p++;
            return std::stoi(item.substr(p));
        };
        int t = (item.find("\"wood\"") != std::string::npos) ? 1 : (item.find("\"stone\"") != std::string::npos ? 2 : 3);
        out.push_back({gi("x"), gi("y"), gi("z"), t});
        pos = cb + 1;
    }
    return true;
}

struct GridState {
    uint8_t type[5760]; int16_t hp[5760]; uint8_t dist[5760];
    void clear() { std::fill(type, type + 5760, 0); std::fill(hp, hp + 5760, 0); }
    int enforce_support() {
        std::fill(dist, dist + 5760, 255);
        int q0[5760], q1[5760], q2[5760], n0=0, n1=0, n2=0;
        for (int i = 0; i < 576; ++i) if (type[i]) { dist[i]=0; q0[n0++]=i; }
        for (int y=11;y<=12;++y) for (int x=11;x<=12;++x) { int id=idx3(x,y,2); if (type[id]&&dist[id]>0){dist[id]=0;q0[n0++]=id;} }
        const int dx[4]={1,-1,0,0}, dy[4]={0,0,1,-1};
        auto exp = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
            for (int i=0;i<nc;++i) {
                int id=qc[i]; if(dist[id]!=dc) continue;
                int x=id%24, y=(id/24)%24, z=id/576;
                if(z+1<10){ int u=id+576; if(type[u]&&dist[u]>dc){dist[u]=dc;qc[nc++]=u;} }
                if(qn) for(int d=0;d<4;++d){ int nx=x+dx[d],ny=y+dy[d]; if(nx>=0&&nx<24&&ny>=0&&ny<24){int v=idx3(nx,ny,z); if(type[v]&&dist[v]>dc+1){dist[v]=dc+1;qn[(*nn)++]=v;}}}
            }
        };
        exp(q0,n0,q1,&n1,0); exp(q1,n1,q2,&n2,1); exp(q2,n2,nullptr,nullptr,2);
        int rem=0; for(int i=0;i<5760;++i) if(type[i]&&dist[i]>2){type[i]=0;hp[i]=0;rem++;}
        return rem;
    }
};

struct Cell3 { int x, y, z; };
void trace_p(double x0, double y0, double xt, double yt, double hm, std::vector<Cell3>& c) {
    c.clear(); double a=3-4*hm, b=4*hm-2.5, cc=0.5, te=(-b-std::sqrt(b*b-4*a*cc))/(2*a);
    double ts[128]; int nt=0; ts[nt++]=0; ts[nt++]=te; double dx=xt-x0, dy=yt-y0;
    if(std::abs(dx)>1e-12) for(int k=0;k<=24;++k){double t=(k-x0)/dx; if(t>1e-12&&t<te-1e-12) ts[nt++]=t;}
    if(std::abs(dy)>1e-12) for(int k=0;k<=24;++k){double t=(k-y0)/dy; if(t>1e-12&&t<te-1e-12) ts[nt++]=t;}
    for(int k=1;k<=10;++k){double d=b*b-4*a*(cc-k); if(d>0){double s=std::sqrt(d),t1=(-b+s)/(2*a),t2=(-b-s)/(2*a); if(t1>1e-12&&t1<te-1e-12)ts[nt++]=t1; if(t2>1e-12&&t2<te-1e-12)ts[nt++]=t2;}}
    std::sort(ts,ts+nt);
    for(int i=0;i+1<nt;++i){if(ts[i+1]-ts[i]<1e-11)continue; double tm=0.5*(ts[i]+ts[i+1]);
        int ix=std::floor(x0+tm*dx), iy=std::floor(y0+tm*dy), iz=std::floor((a*tm+b)*tm+cc);
        if(in_grid(ix,iy,iz)&&(c.empty()||c.back().x!=ix||c.back().y!=iy||c.back().z!=iz)) c.push_back({ix,iy,iz});
    }
}
void trace_r(double x0, double y0, double xt, double yt, std::vector<Cell3>& c) {
    c.clear(); double ts[64]; int nt=0; ts[nt++]=0; ts[nt++]=1; double dx=xt-x0, dy=yt-y0;
    if(std::abs(dx)>1e-12) for(int k=0;k<=24;++k){double t=(k-x0)/dx; if(t>1e-12&&t<1-1e-12) ts[nt++]=t;}
    if(std::abs(dy)>1e-12) for(int k=0;k<=24;++k){double t=(k-y0)/dy; if(t>1e-12&&t<1-1e-12) ts[nt++]=t;}
    std::sort(ts,ts+nt);
    for(int i=0;i+1<nt;++i){if(ts[i+1]-ts[i]<1e-11)continue; double tm=0.5*(ts[i]+ts[i+1]);
        int ix=std::floor(x0+tm*dx), iy=std::floor(y0+tm*dy);
        if(in_grid(ix,iy,0)&&(c.empty()||c.back().x!=ix||c.back().y!=iy)) c.push_back({ix,iy,0});
    }
}

int main(int argc, char** argv) {
    std::vector<BlockSpec> fort; load_fort(argv[1], fort);
    int init_cost = 0; for (auto& b : fort) init_cost += block_cost(b.type);

    const int NS = 200;
    double alive[16] = {}, avg_coins[16] = {}, avg_core[16] = {}, collapsed[16] = {}, burned[16] = {}, unrep_skip[16] = {};
    double top_dmg = 0, side_b_dmg = 0, ram_core_dmg = 0;

    for (int si = 0; si < NS; ++si) {
        std::mt19937_64 rng(55555ULL + si * 9973ULL);
        std::uniform_int_distribution<int> ed(0,3);
        std::uniform_real_distribution<double> ep(0.5,23.5), hd(3.0,9.0), rt(11.1,12.9);
        std::normal_distribution<double> be(0,1.6), fe(0,2.4);
        auto se = [&](double& x0, double& y0){int e=ed(rng);double u=ep(rng); x0=(e==0)?0:(e==1?24:u); y0=(e==2)?0:(e==3?24:u);};

        GridState g; g.clear();
        for (auto& b : fort) { int id=idx3(b.x,b.y,b.z); g.type[id]=b.type; g.hp[id]=block_max_hp(b.type); }
        int coins = 1000 - init_cost, core_hp = 100;
        const int fdx[6]={0,1,-1,0,0,0}, fdy[6]={0,0,0,1,-1,0}, fdz[6]={1,0,0,0,0,-1};

        for (int n = 1; n <= 15; ++n) {
            struct Sh { int k; std::vector<Cell3> p; };
            std::vector<Sh> ws;
            for (int i=0;i<4+n;++i){Sh s{0,{}}; double x0,y0;se(x0,y0); trace_p(x0,y0,12+be(rng),12+be(rng),hd(rng),s.p); ws.push_back(s);}
            if(n%2==0) for(int i=0;i<n;++i){Sh s{1,{}}; double x0,y0;se(x0,y0); trace_p(x0,y0,12+fe(rng),12+fe(rng),hd(rng),s.p); ws.push_back(s);}
            std::shuffle(ws.begin(), ws.end(), rng);
            if(n%3==0) for(int i=0;i<2;++i){Sh s{2,{}}; double x0,y0;se(x0,y0); trace_r(x0,y0,rt(rng),rt(rng),s.p); ws.push_back(s);}

            int bd = 60+6*n, rd = 200+20*n;
            for (auto& sh : ws) {
                if (sh.k != 1) {
                    int dmg = sh.k==0 ? bd : rd;
                    Cell3 prev{-1,-1,-1};
                    for (auto& c : sh.p) {
                        if (is_core(c.x,c.y,c.z)) {
                            if (sh.k == 2) ram_core_dmg += dmg;
                            else if (prev.z >= 2) top_dmg += dmg;
                            else side_b_dmg += dmg;
                            core_hp -= dmg;
                            break;
                        }
                        prev = c;
                        int id = idx3(c.x,c.y,c.z);
                        if (g.type[id]) {
                            if (dmg < g.hp[id]) { g.hp[id] -= dmg; break; }
                            else { dmg -= g.hp[id]; g.type[id]=0; g.hp[id]=0; collapsed[n] += g.enforce_support(); if(dmg<=0) break; }
                        }
                    }
                    if (core_hp <= 0) break;
                } else {
                    for (auto& c : sh.p) {
                        if (is_core(c.x,c.y,c.z)) break;
                        int id = idx3(c.x,c.y,c.z);
                        if (g.type[id]) {
                            if (g.type[id]==1) {
                                int q[8],h=0,t=0; q[t++]=id; g.type[id]=0; g.hp[id]=0;
                                while(h<t&&t<8){int u=q[h++],ux=u%24,uy=(u/24)%24,uz=u/576;
                                    for(int d=0;d<6;++d){int nx=ux+fdx[d],ny=uy+fdy[d],nz=uz+fdz[d];
                                        if(in_grid(nx,ny,nz)){int v=idx3(nx,ny,nz); if(g.type[v]==1){g.type[v]=0;g.hp[v]=0;q[t++]=v;if(t==8)break;}}}}
                                burned[n] += t;
                                collapsed[n] += g.enforce_support();
                            }
                            break;
                        }
                    }
                }
            }
            if (core_hp <= 0) break;
            alive[n]++;
            for (auto& b : fort) {
                int id = idx3(b.x,b.y,b.z);
                if (g.type[id]) continue;
                bool sup = (b.z==0) || is_top_of_core(b.x,b.y,b.z) || (g.type[idx3(b.x,b.y,b.z-1)]!=0);
                if (!sup) { unrep_skip[n]++; continue; }
                int c = block_cost(b.type);
                if (coins >= c) { coins -= c; g.type[id]=b.type; g.hp[id]=block_max_hp(b.type); }
            }
            avg_coins[n] += coins;
            avg_core[n] += core_hp;
        }
    }
    std::cout << "Core dmg split: TopBoulder=" << top_dmg/NS << " SideBoulder=" << side_b_dmg/NS << " Ram=" << ram_core_dmg/NS << "\n";
    for (int n = 1; n <= 14; ++n) {
        if (alive[n] == 0) break;
        std::cout << "W" << std::setw(2) << n << ": Alive=" << std::setw(5) << (100.0*alive[n]/NS) << "%"
                  << " CoinsEnd=" << std::setw(5) << std::fixed << std::setprecision(1) << (avg_coins[n]/alive[n])
                  << " CoreHP=" << std::setw(5) << (avg_core[n]/alive[n])
                  << " Collapsed=" << (collapsed[n]/NS)
                  << " Burned=" << (burned[n]/NS)
                  << " UnrepSkip=" << (unrep_skip[n]/alive[n]) << "\n";
    }
    return 0;
}
