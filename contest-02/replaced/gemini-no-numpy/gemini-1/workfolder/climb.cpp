#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

struct BlockSpec { int x, y, z, type, prio; };
static inline int block_cost(int t) { return t == 1 ? 1 : (t == 2 ? 3 : 14); }
static inline int block_max_hp(int t) { return t == 1 ? 30 : (t == 2 ? 80 : 240); }
static inline int idx3(int x, int y, int z) { return (z * 24 + y) * 24 + x; }
static inline bool in_grid(int x, int y, int z) { return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10; }
static inline bool is_core(int x, int y, int z) { return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1); }
static inline bool is_top_of_core(int x, int y, int z) { return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12); }
static inline int ring_of(int x, int y) { return std::max(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2; }
static inline int min_d_of(int x, int y) { return std::min(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2; }

struct CompiledFort {
    int n, init_cost;
    int16_t cell_id[1000];
    uint8_t btype[1000], bcost[1000], is_root[1000], has_dep[1000];
    int16_t max_hp[1000], below_slot[1000], up_slot[1000], side_slot[1000][4];
    int16_t grid_to_slot[5760];
};

bool compile_and_validate(const std::vector<BlockSpec>& blocks, CompiledFort& cf) {
    if (blocks.empty() || blocks.size() > 1000) return false;
    std::fill(cf.grid_to_slot, cf.grid_to_slot + 5760, -1);
    cf.n = (int)blocks.size(); cf.init_cost = 0;
    for (int i = 0; i < cf.n; ++i) {
        const auto& b = blocks[i];
        if (!in_grid(b.x, b.y, b.z) || is_core(b.x, b.y, b.z)) return false;
        if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) return false;
        int id = idx3(b.x, b.y, b.z);
        if (cf.grid_to_slot[id] != -1) return false;
        cf.grid_to_slot[id] = (int16_t)i;
        cf.cell_id[i] = (int16_t)id;
        cf.btype[i] = (uint8_t)b.type;
        cf.max_hp[i] = (int16_t)block_max_hp(b.type);
        cf.bcost[i] = (uint8_t)block_cost(b.type);
        cf.init_cost += cf.bcost[i];
        cf.is_root[i] = (b.z == 0 || is_top_of_core(b.x, b.y, b.z)) ? 1 : 0;
    }
    if (cf.init_cost > 1000) return false;
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    for (int i = 0; i < cf.n; ++i) {
        const auto& b = blocks[i];
        cf.below_slot[i] = cf.is_root[i] ? -2 : cf.grid_to_slot[idx3(b.x, b.y, b.z - 1)];
        cf.up_slot[i] = (b.z + 1 < 10) ? cf.grid_to_slot[idx3(b.x, b.y, b.z + 1)] : -1;
        bool dep = (cf.up_slot[i] >= 0);
        for (int d = 0; d < 4; ++d) {
            int nx = b.x + dx[d], ny = b.y + dy[d];
            if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                int16_t s = cf.grid_to_slot[idx3(nx, ny, b.z)];
                cf.side_slot[i][d] = s;
                if (s >= 0 && b.z > 0) dep = true;
            } else cf.side_slot[i][d] = -1;
        }
        cf.has_dep[i] = dep ? 1 : 0;
    }
    uint8_t dist[1000]; std::fill(dist, dist + cf.n, 255);
    int q0[1000], q1[1000], q2[1000], n0 = 0, n1 = 0, n2 = 0;
    for (int i = 0; i < cf.n; ++i) if (cf.is_root[i]) { dist[i] = 0; q0[n0++] = i; }
    auto exp = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
        for (int i = 0; i < nc; ++i) {
            int u = qc[i]; if (dist[u] != dc) continue;
            int16_t up = cf.up_slot[u]; if (up >= 0 && dist[up] > dc) { dist[up] = dc; qc[nc++] = up; }
            if (qn) for (int d = 0; d < 4; ++d) { int16_t v = cf.side_slot[u][d]; if (v >= 0 && dist[v] > dc + 1) { dist[v] = dc + 1; qn[(*nn)++] = v; } }
        }
    };
    exp(q0, n0, q1, &n1, 0); exp(q1, n1, q2, &n2, 1); exp(q2, n2, nullptr, nullptr, 2);
    for (int i = 0; i < cf.n; ++i) if (dist[i] > 2) return false;
    return true;
}

struct FastShot { uint8_t kind, len; int16_t cells[48]; };
struct FastSiege { std::vector<FastShot> waves[41]; };

void trace_parabola_fast(double x0, double y0, double xt, double yt, double h_mid, FastShot& sh) {
    sh.len = 0; double a = 3.0 - 4.0 * h_mid, b = 4.0 * h_mid - 2.5, c = 0.5;
    double t_end = (-b - std::sqrt(b * b - 4.0 * a * c)) / (2.0 * a);
    double ts[128]; int nt = 0; ts[nt++] = 0.0; ts[nt++] = t_end;
    double dx = xt - x0, dy = yt - y0;
    if (std::abs(dx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / dx; if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t; }
    if (std::abs(dy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / dy; if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t; }
    for (int k = 1; k <= 10; ++k) {
        double disc = b * b - 4.0 * a * (c - k);
        if (disc > 0.0) {
            double sd = std::sqrt(disc), t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }
    std::sort(ts, ts + nt); int16_t last = -999;
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy), iz = (int)std::floor((a * tm + b) * tm + c);
        if (in_grid(ix, iy, iz)) {
            int16_t cid = is_core(ix, iy, iz) ? -1 : (int16_t)idx3(ix, iy, iz);
            if (cid != last) { sh.cells[sh.len++] = cid; last = cid; if (cid == -1 || sh.len == 48) break; }
        }
    }
}

void trace_ram_fast(double x0, double y0, double xt, double yt, FastShot& sh) {
    sh.len = 0; double ts[64]; int nt = 0; ts[nt++] = 0.0; ts[nt++] = 1.0;
    double dx = xt - x0, dy = yt - y0;
    if (std::abs(dx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / dx; if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t; }
    if (std::abs(dy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / dy; if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t; }
    std::sort(ts, ts + nt); int16_t last = -999;
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy);
        if (in_grid(ix, iy, 0)) {
            int16_t cid = is_core(ix, iy, 0) ? -1 : (int16_t)idx3(ix, iy, 0);
            if (cid != last) { sh.cells[sh.len++] = cid; last = cid; if (cid == -1 || sh.len == 48) break; }
        }
    }
}

void gen_fast_siege(uint64_t seed, FastSiege& s) {
    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> edge_pos(0.5, 23.5), h_dist(3.0, 9.0), ram_t(11.1, 12.9);
    std::normal_distribution<double> b_err(0.0, 1.6), f_err(0.0, 2.4);
    auto sample_edge = [&](double& x0, double& y0) {
        int e = edge_dist(rng); double u = edge_pos(rng);
        if (e == 0) { x0 = 0.0; y0 = u; } else if (e == 1) { x0 = 24.0; y0 = u; }
        else if (e == 2) { x0 = u; y0 = 0.0; } else { x0 = u; y0 = 24.0; }
    };
    for (int n = 1; n <= 40; ++n) {
        auto& w = s.waves[n]; w.clear();
        int nb = 4 + n, nf = (n % 2 == 0) ? n : 0;
        for (int i = 0; i < nb; ++i) {
            FastShot sh; sh.kind = 0; double x0, y0; sample_edge(x0, y0);
            trace_parabola_fast(x0, y0, 12.0 + b_err(rng), 12.0 + b_err(rng), h_dist(rng), sh);
            w.push_back(sh);
        }
        for (int i = 0; i < nf; ++i) {
            FastShot sh; sh.kind = 1; double x0, y0; sample_edge(x0, y0);
            trace_parabola_fast(x0, y0, 12.0 + f_err(rng), 12.0 + f_err(rng), h_dist(rng), sh);
            w.push_back(sh);
        }
        std::shuffle(w.begin(), w.end(), rng);
        if (n % 3 == 0) for (int i = 0; i < 2; ++i) {
            FastShot sh; sh.kind = 2; double x0, y0; sample_edge(x0, y0);
            trace_ram_fast(x0, y0, ram_t(rng), ram_t(rng), sh);
            w.push_back(sh);
        }
    }
}

int sim_fast(const CompiledFort& cf, const FastSiege& siege) {
    int16_t hp[1000]; std::copy(cf.max_hp, cf.max_hp + cf.n, hp);
    uint8_t dist[1000]; int q0[1000], q1[1000], q2[1000];
    auto check_sup = [&]() {
        std::fill(dist, dist + cf.n, 255);
        int n0 = 0, n1 = 0, n2 = 0;
        for (int i = 0; i < cf.n; ++i) if (hp[i] > 0 && cf.is_root[i]) { dist[i] = 0; q0[n0++] = i; }
        auto exp = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
            for (int i = 0; i < nc; ++i) {
                int u = qc[i]; if (dist[u] != dc) continue;
                int16_t up = cf.up_slot[u]; if (up >= 0 && hp[up] > 0 && dist[up] > dc) { dist[up] = dc; qc[nc++] = up; }
                if (qn) for (int d = 0; d < 4; ++d) { int16_t v = cf.side_slot[u][d]; if (v >= 0 && hp[v] > 0 && dist[v] > dc + 1) { dist[v] = dc + 1; qn[(*nn)++] = v; } }
            }
        };
        exp(q0, n0, q1, &n1, 0); exp(q1, n1, q2, &n2, 1); exp(q2, n2, nullptr, nullptr, 2);
        for (int i = 0; i < cf.n; ++i) if (hp[i] > 0 && dist[i] > 2) hp[i] = 0;
    };
    int coins = 1000 - cf.init_cost, core_hp = 100;
    for (int n = 1; n <= 40; ++n) {
        int bd = 60 + 6 * n, rd = 200 + 20 * n;
        for (const auto& sh : siege.waves[n]) {
            if (sh.kind != 1) {
                int dmg = (sh.kind == 0) ? bd : rd;
                for (int k = 0; k < sh.len; ++k) {
                    int16_t cid = sh.cells[k];
                    if (cid == -1) { core_hp -= dmg; if (core_hp <= 0) return n - 1; break; }
                    int16_t s = cf.grid_to_slot[cid];
                    if (s >= 0 && hp[s] > 0) {
                        if (dmg < hp[s]) { hp[s] -= (int16_t)dmg; break; }
                        else { dmg -= hp[s]; hp[s] = 0; if (cf.has_dep[s]) check_sup(); if (dmg <= 0) break; }
                    }
                }
            } else {
                for (int k = 0; k < sh.len; ++k) {
                    int16_t cid = sh.cells[k]; if (cid == -1) break;
                    int16_t s = cf.grid_to_slot[cid];
                    if (s >= 0 && hp[s] > 0) {
                        if (cf.btype[s] == 1) {
                            int fq[8], fh = 0, ft = 0; fq[ft++] = s; hp[s] = 0; bool any_dep = cf.has_dep[s];
                            while (fh < ft && ft < 8) {
                                int u = fq[fh++];
                                int16_t nb[6] = {cf.up_slot[u], cf.side_slot[u][0], cf.side_slot[u][1], cf.side_slot[u][2], cf.side_slot[u][3], cf.below_slot[u]};
                                for (int d = 0; d < 6; ++d) {
                                    int16_t v = nb[d];
                                    if (v >= 0 && hp[v] > 0 && cf.btype[v] == 1) {
                                        hp[v] = 0; any_dep = any_dep || cf.has_dep[v]; fq[ft++] = v; if (ft == 8) break;
                                    }
                                }
                            }
                            if (any_dep) check_sup();
                        }
                        break;
                    }
                }
            }
        }
        if (n < 40 && coins > 0) {
            for (int i = 0; i < cf.n; ++i) {
                if (hp[i] > 0 || coins < cf.bcost[i]) continue;
                int16_t bs = cf.below_slot[i];
                if (bs == -2 || (bs >= 0 && hp[bs] > 0)) { coins -= cf.bcost[i]; hp[i] = cf.max_hp[i]; }
            }
        }
    }
    return 40;
}

struct OrbitDef { int u, v, z; std::vector<std::pair<int, int>> cells; };
struct Genome { std::vector<uint8_t> mat; std::vector<int> prio; };

// Modes:
// 0=empty, 1=wood, 2=stone, 3=iron
// 4=even wood / odd empty
// 5=odd wood / even empty
// 6=even wood / odd stone
// 7=odd wood / even stone
// 8=firebreak wood ((x+2y)%3==0 ? stone : wood)
// 9=firebreak wood+gap ((x+2y)%3==0 ? 0 : wood)

void build_orbits(std::vector<OrbitDef>& orbits) {
    orbits.clear();
    for (int z = 0; z <= 6; ++z) {
        for (int u = 0; u <= 11; ++u) {
            if (z == 0 && u < 3) continue;
            if (z >= 1 && u > 4) continue;
            if (z == 1 && u == 0) continue;
            for (int v = 0; v <= u; ++v) {
                OrbitDef od{u, v, z, {}};
                for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y)
                    if (ring_of(x, y) == u && min_d_of(x, y) == v) od.cells.push_back({x, y});
                orbits.push_back(std::move(od));
            }
        }
    }
}

void decode_genome(const Genome& g, const std::vector<OrbitDef>& orbits, std::vector<BlockSpec>& out) {
    int ct[24][24][10] = {}, cp[24][24][10] = {};
    for (size_t i = 0; i < orbits.size(); ++i) {
        uint8_t m = g.mat[i]; if (m == 0) continue;
        int z = orbits[i].z;
        for (auto [x, y] : orbits[i].cells) {
            int par = (x + y + z) & 1;
            int m3 = (x + 2 * y + z) % 3;
            int t = 0;
            if (m == 1) t = 1;
            else if (m == 2) t = 2;
            else if (m == 3) t = 3;
            else if (m == 4) t = (par == 0) ? 1 : 0;
            else if (m == 5) t = (par == 1) ? 1 : 0;
            else if (m == 6) t = (par == 0) ? 1 : 2;
            else if (m == 7) t = (par == 1) ? 1 : 2;
            else if (m == 8) t = (m3 == 0) ? 2 : 1;
            else if (m == 9) t = (m3 == 0) ? 0 : 1;
            if (t != 0) { ct[x][y][z] = t; cp[x][y][z] = g.prio[i]; }
        }
    }
    out.clear();
    for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y) {
        int cur_p = -1000000;
        for (int z = 0; z < 10; ++z) if (ct[x][y][z] != 0) {
            int p = std::max(cp[x][y][z], cur_p + 1); cur_p = p;
            out.push_back({x, y, z, ct[x][y][z], p});
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const BlockSpec& a, const BlockSpec& b) {
        if (a.prio != b.prio) return a.prio < b.prio;
        if (a.z != b.z) return a.z < b.z;
        if (a.x != b.x) return a.x < b.x;
        return a.y < b.y;
    });
}

void write_json(const std::string& path, const std::vector<BlockSpec>& fort) {
    std::ofstream f(path); f << "{\"blocks\": [\n";
    for (size_t i = 0; i < fort.size(); ++i) {
        const char* tn = (fort[i].type == 1) ? "wood" : (fort[i].type == 2 ? "stone" : "iron");
        f << "  {\"x\": " << fort[i].x << ", \"y\": " << fort[i].y << ", \"z\": " << fort[i].z
          << ", \"type\": \"" << tn << "\"}" << (i + 1 < fort.size() ? "," : "") << "\n";
    }
    f << "]}\n";
}

int main() {
    std::vector<OrbitDef> orbits; build_orbits(orbits);
    std::cout << "Focused D4 orbits: " << orbits.size() << "\n";

    const int N_TRAIN = 300, N_VAL = 1200;
    std::vector<FastSiege> train_s(N_TRAIN), val_s(N_VAL);
    for (int i = 0; i < N_TRAIN; ++i) gen_fast_siege(777111ULL + i * 104729ULL, train_s[i]);
    for (int i = 0; i < N_VAL; ++i) gen_fast_siege(888222ULL + i * 1299709ULL, val_s[i]);

    auto eval_set = [&](const CompiledFort& cf, const std::vector<FastSiege>& sset) -> double {
        long long tot = 0;
        for (const auto& s : sset) tot += sim_fast(cf, s);
        return (double)tot / sset.size();
    };

    // Build 8 distinct architectural seeds with varying Cost/RepairPool ratios (Cost 400..820)!
    auto make_seed = [&](int idx) -> Genome {
        Genome g; g.mat.assign(orbits.size(), 0); g.prio.assign(orbits.size(), 0);
        for (size_t i = 0; i < orbits.size(); ++i) {
            int u = orbits[i].u, v = orbits[i].v, z = orbits[i].z;
            // Smart priority: core roof & critical supports first, inner ram next, outer ram last!
            if (u == 0) g.prio[i] = 10 + z;
            else if (u == 1) g.prio[i] = 30 + z * 5 + v;
            else if (u == 3 && (z == 0 || z == 1) && v <= 1) g.prio[i] = 20 + z * 2 + v; // critical support base!
            else if (u == 2) g.prio[i] = 60 + z * 5 + v;
            else if (z == 0) g.prio[i] = 200 + u * 20 + v;
            else g.prio[i] = 120 + u * 10 + z * 5 + v;

            if (idx == 0) {
                // Wood-core + Stone-shell hood + Solid cheap Wood/Firebreak ram disk (Cost ~ 480, Rep ~ 520!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 1);
                if (u == 1 && z == 1) g.mat[i] = 2;
                if (u == 1 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 1);
                if (u == 2 && v <= 1 && z == 1) g.mat[i] = 2;
                if (u == 2 && v <= 1 && z == 2) g.mat[i] = 1;
                if (u == 2 && v <= 1 && z == 3) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 10 && (u * u + v * v <= 105)) g.mat[i] = 9; // 2/3 wood with firebreak gaps!
            } else if (idx == 1) {
                // Same as 0, but solid wood + 1/3 stone firebreaks at z=0 up to R^2<=85 (Cost ~ 560, Rep ~ 440!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 6);
                if (u == 1 && z == 1) g.mat[i] = 2;
                if (u == 1 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 6);
                if (u == 2 && v <= 1 && z >= 1 && z <= 3) g.mat[i] = (z == 2 ? 1 : 2);
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 9 && (u * u + v * v <= 85)) g.mat[i] = (u == 4 ? 8 : 9);
            } else if (idx == 2) {
                // Ultra-low-cost pure wood+stone-cap hood + solid wood ram bands (Cost ~ 420, Rep ~ 580!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 1);
                if (u == 1 && z == 1) g.mat[i] = 2;
                if (u == 1 && z >= 2 && z <= 3) g.mat[i] = (z == 3 ? 2 : 1);
                if (u == 2 && v <= 1 && z == 1) g.mat[i] = 2;
                if (u == 2 && v <= 1 && z == 2) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && z == 1) g.mat[i] = 2;
                if (u == 3 && v <= 1 && z == 2) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 10 && v <= (13 - u)) g.mat[i] = 1; // pure wood ram field!
            } else if (idx == 3) {
                // Stone hood (like v2) + pure wood/firebreak ram circle (Cost ~ 640, Rep ~ 360!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = 2;
                if (u == 1 && z >= 1 && z <= 4) g.mat[i] = 2;
                if (u == 2 && v <= 1 && z >= 1 && z <= 3) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 10 && (u * u + v * v <= 102)) g.mat[i] = 9;
            } else if (idx == 4) {
                // Stone hood + solid wood ram circle (Cost ~ 700, Rep ~ 300!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = 2;
                if (u == 1 && z >= 1 && z <= 4) g.mat[i] = 2;
                if (u == 2 && v <= 1 && z >= 1 && z <= 3) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 9 && (u * u + v * v <= 85)) g.mat[i] = 1;
            } else if (idx == 5) {
                // v2 baseline (Cost = 814)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = 2;
                if (u == 1 && z >= 1 && z <= 4) g.mat[i] = 2;
                if (u == 2 && v <= 1 && z >= 1 && z <= 3) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u == 4) g.mat[i] = 2;
                if (z == 0 && u == 5) g.mat[i] = 6;
                if (z == 0 && u >= 6 && u <= 10 && v <= (13 - u)) g.mat[i] = 4;
            } else if (idx == 6) {
                // Minimal 8-cell bridge (v==0 only on u=2,3 z>=1!) + wood-filled hood + cheap ram disk (Cost ~ 380!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 1);
                if (u == 1 && v == 0 && z == 1) g.mat[i] = 2;
                if (u == 1 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 1); // corners at z=2 supported from u=0 z=2!
                if (u == 2 && v == 0 && z >= 1 && z <= 3) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v == 0 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 10 && (u * u + v * v <= 102)) g.mat[i] = 9;
            } else {
                // Pure ground+core repairable (NO overhang at z=1!), wood interior + stone roof at u=3!
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 1);
                if (u == 1 && z == 2) g.mat[i] = 2; // 1-time overhang collar at z=2
                if (u == 3 && z >= 0 && z <= 6) g.mat[i] = (z == 6 || z == 0) ? 2 : 6;
                if (z == 0 && u >= 4 && u <= 9 && (u * u + v * v <= 85)) g.mat[i] = 9;
            }
        }
        return g;
    };

    // First print initial seed scores!
    for (int s = 0; s < 8; ++s) {
        Genome g = make_seed(s);
        std::vector<BlockSpec> bl; CompiledFort cf;
        decode_genome(g, orbits, bl);
        if (compile_and_validate(bl, cf)) {
            std::cout << "Seed " << s << ": Cost=" << cf.init_cost << " Rep=" << (1000 - cf.init_cost)
                      << " Train=" << std::fixed << std::setprecision(3) << eval_set(cf, train_s) << "\n";
        } else {
            std::cout << "Seed " << s << ": INVALID\n";
        }
    }

    // Run low-temperature SA + greedy coordinate climb across 8 threads for 30 seconds!
    std::vector<Genome> out_g(8);
    std::vector<double> out_sc(8, 0.0);
    auto t0 = std::chrono::steady_clock::now();
    std::atomic<long long> evals{0};

    std::vector<std::thread> ths;
    for (int tid = 0; tid < 8; ++tid) {
        ths.emplace_back([&, tid]() {
            std::mt19937_64 rng(424242ULL + tid * 99991ULL);
            Genome cur = make_seed(tid);
            std::vector<BlockSpec> bl; CompiledFort cf;
            decode_genome(cur, orbits, bl);
            double cur_sc = compile_and_validate(bl, cf) ? eval_set(cf, train_s) : 0.0;
            Genome best = cur; double best_sc = cur_sc;

            std::uniform_int_distribution<size_t> od(0, orbits.size() - 1);
            std::uniform_int_distribution<int> md(0, 9);
            std::uniform_int_distribution<int> pd(0, 500);
            std::uniform_real_distribution<double> u01(0.0, 1.0);

            int it = 0;
            while (true) {
                double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                if (el > 30.0) break;
                it++;
                // Very low temperature so we climb cleanly without adding random junk!
                double temp = 0.04 * std::pow(0.02, el / 30.0);

                Genome cand = cur;
                int mv = (int)(rng() % 10);
                if (mv < 7) {
                    size_t i = od(rng);
                    uint8_t m = (uint8_t)md(rng);
                    if (m == 3 && orbits[i].u > 2) m = 2;
                    cand.mat[i] = m;
                } else if (mv < 9) {
                    size_t i1 = od(rng), i2 = od(rng);
                    uint8_t m1 = (uint8_t)md(rng), m2 = (uint8_t)md(rng);
                    if (m1 == 3 && orbits[i1].u > 2) m1 = 0;
                    if (m2 == 3 && orbits[i2].u > 2) m2 = 0;
                    cand.mat[i1] = m1; cand.mat[i2] = m2;
                } else {
                    size_t i = od(rng);
                    cand.prio[i] = pd(rng);
                }

                decode_genome(cand, orbits, bl);
                if (!compile_and_validate(bl, cf)) continue;
                double sc = eval_set(cf, train_s);
                evals.fetch_add(1, std::memory_order_relaxed);

                if (sc >= cur_sc || u01(rng) < std::exp((sc - cur_sc) / std::max(0.0005, temp))) {
                    cur = std::move(cand); cur_sc = sc;
                    if (sc > best_sc) { best = cur; best_sc = sc; }
                }
                if ((it % 150) == 0 && cur_sc < best_sc - 0.08) {
                    cur = best; cur_sc = best_sc;
                }
            }
            out_g[tid] = best; out_sc[tid] = best_sc;
        });
    }
    for (auto& t : ths) t.join();

    std::cout << "Total evaluations: " << evals.load() << "\n";
    std::vector<std::pair<double, int>> rank;
    for (int tid = 0; tid < 8; ++tid) {
        std::vector<BlockSpec> bl; CompiledFort cf;
        decode_genome(out_g[tid], orbits, bl);
        if (compile_and_validate(bl, cf)) {
            double vsc = eval_set(cf, val_s);
            std::cout << "T" << tid << ": Train=" << std::fixed << std::setprecision(3) << out_sc[tid]
                      << " Val(1200)=" << vsc << " Blocks=" << cf.n << " Cost=" << cf.init_cost << " Rep=" << (1000 - cf.init_cost) << "\n";
            rank.push_back({vsc, tid});
            write_json("cand_t" + std::to_string(tid) + ".json", bl);
        }
    }
    std::sort(rank.rbegin(), rank.rend());
    std::cout << "Best thread: T" << rank[0].second << " Val=" << rank[0].first << "\n";
    return 0;
}
