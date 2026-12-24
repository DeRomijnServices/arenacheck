#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>

struct BlockSpec { int x, y, z, type; }; // 1=wood, 2=stone, 3=iron
static inline int block_cost(int t) { return t == 1 ? 1 : (t == 2 ? 3 : 14); }
static inline int block_max_hp(int t) { return t == 1 ? 30 : (t == 2 ? 80 : 240); }
static inline int idx3(int x, int y, int z) { return (z * 24 + y) * 24 + x; }
static inline bool in_grid(int x, int y, int z) { return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10; }
static inline bool is_core(int x, int y, int z) { return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1); }
static inline bool is_top_of_core(int x, int y, int z) { return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12); }

struct GridState {
    uint8_t type[5760];
    int16_t hp[5760];
    uint8_t dist[5760];
    void clear() { std::fill(type, type + 5760, 0); std::fill(hp, hp + 5760, 0); }
    int enforce_support() {
        std::fill(dist, dist + 5760, 255);
        int q0[5760], q1[5760], q2[5760];
        int n0 = 0, n1 = 0, n2 = 0;
        for (int i = 0; i < 576; ++i) if (type[i] != 0) { dist[i] = 0; q0[n0++] = i; }
        for (int y = 11; y <= 12; ++y)
            for (int x = 11; x <= 12; ++x) {
                int idc = idx3(x, y, 2);
                if (type[idc] != 0 && dist[idc] > 0) { dist[idc] = 0; q0[n0++] = idc; }
            }
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        auto expand = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
            for (int i = 0; i < nc; ++i) {
                int id = qc[i];
                if (dist[id] != dc) continue;
                int x = id % 24, y = (id / 24) % 24, z = id / 576;
                if (z + 1 < 10) {
                    int uid = id + 576;
                    if (type[uid] != 0 && dist[uid] > dc) { dist[uid] = dc; qc[nc++] = uid; }
                }
                if (qn) {
                    for (int d = 0; d < 4; ++d) {
                        int nx = x + dx[d], ny = y + dy[d];
                        if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                            int nid = idx3(nx, ny, z);
                            if (type[nid] != 0 && dist[nid] > dc + 1) { dist[nid] = dc + 1; qn[(*nn)++] = nid; }
                        }
                    }
                }
            }
        };
        expand(q0, n0, q1, &n1, 0);
        expand(q1, n1, q2, &n2, 1);
        expand(q2, n2, nullptr, nullptr, 2);
        int rem = 0;
        for (int i = 0; i < 5760; ++i) if (type[i] != 0 && dist[i] > 2) { type[i] = 0; hp[i] = 0; rem++; }
        return rem;
    }
};

struct Cell3 { int x, y, z; };
struct Shot { int kind; std::vector<Cell3> path; };
struct PrecomputedSiege { std::vector<Shot> waves[41]; };

void trace_parabola(double x0, double y0, double xt, double yt, double h_mid, std::vector<Cell3>& cells) {
    cells.clear();
    double a = 3.0 - 4.0 * h_mid, b = 4.0 * h_mid - 2.5, c = 0.5;
    double t_end = (-b - std::sqrt(b * b - 4.0 * a * c)) / (2.0 * a);
    double ts[128]; int nt = 0; ts[nt++] = 0.0; ts[nt++] = t_end;
    double dx = xt - x0, dy = yt - y0;
    if (std::abs(dx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / dx; if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t; }
    if (std::abs(dy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / dy; if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t; }
    for (int k = 1; k <= 10; ++k) {
        double disc = b * b - 4.0 * a * (c - k);
        if (disc > 0.0) {
            double sd = std::sqrt(disc);
            double t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }
    std::sort(ts, ts + nt);
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy), iz = (int)std::floor((a * tm + b) * tm + c);
        if (in_grid(ix, iy, iz) && (cells.empty() || cells.back().x != ix || cells.back().y != iy || cells.back().z != iz))
            cells.push_back({ix, iy, iz});
    }
}

void trace_ram(double x0, double y0, double xt, double yt, std::vector<Cell3>& cells) {
    cells.clear();
    double ts[64]; int nt = 0; ts[nt++] = 0.0; ts[nt++] = 1.0;
    double dx = xt - x0, dy = yt - y0;
    if (std::abs(dx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / dx; if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t; }
    if (std::abs(dy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / dy; if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t; }
    std::sort(ts, ts + nt);
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy);
        if (in_grid(ix, iy, 0) && (cells.empty() || cells.back().x != ix || cells.back().y != iy))
            cells.push_back({ix, iy, 0});
    }
}

void generate_siege(uint64_t seed, PrecomputedSiege& s) {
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
            Shot sh{0, {}}; double x0, y0; sample_edge(x0, y0);
            trace_parabola(x0, y0, 12.0 + b_err(rng), 12.0 + b_err(rng), h_dist(rng), sh.path);
            w.push_back(std::move(sh));
        }
        for (int i = 0; i < nf; ++i) {
            Shot sh{1, {}}; double x0, y0; sample_edge(x0, y0);
            trace_parabola(x0, y0, 12.0 + f_err(rng), 12.0 + f_err(rng), h_dist(rng), sh.path);
            w.push_back(std::move(sh));
        }
        std::shuffle(w.begin(), w.end(), rng);
        if (n % 3 == 0) {
            for (int i = 0; i < 2; ++i) {
                Shot sh{2, {}}; double x0, y0; sample_edge(x0, y0);
                trace_ram(x0, y0, ram_t(rng), ram_t(rng), sh.path);
                w.push_back(std::move(sh));
            }
        }
    }
}

bool check_valid(const std::vector<BlockSpec>& fort, int& cost) {
    GridState g; g.clear(); cost = 0;
    for (const auto& b : fort) {
        if (!in_grid(b.x, b.y, b.z) || is_core(b.x, b.y, b.z)) return false;
        if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) return false;
        int id = idx3(b.x, b.y, b.z);
        if (g.type[id] != 0) return false;
        g.type[id] = (uint8_t)b.type; g.hp[id] = (int16_t)block_max_hp(b.type);
        cost += block_cost(b.type);
    }
    if (cost > 1000) return false;
    return g.enforce_support() == 0;
}

int sim_one(const std::vector<BlockSpec>& fort, int init_cost, const PrecomputedSiege& siege, int& cause) {
    GridState g; g.clear();
    for (const auto& b : fort) { int id = idx3(b.x, b.y, b.z); g.type[id] = (uint8_t)b.type; g.hp[id] = (int16_t)block_max_hp(b.type); }
    int coins = 1000 - init_cost, core_hp = 100;
    const int fdx[6] = {0, 1, -1, 0, 0, 0}, fdy[6] = {0, 0, 0, 1, -1, 0}, fdz[6] = {1, 0, 0, 0, 0, -1};
    for (int n = 1; n <= 40; ++n) {
        int bd = 60 + 6 * n, rd = 200 + 20 * n;
        for (const auto& sh : siege.waves[n]) {
            if (sh.kind == 0 || sh.kind == 2) {
                int dmg = (sh.kind == 0) ? bd : rd;
                for (const auto& c : sh.path) {
                    if (is_core(c.x, c.y, c.z)) {
                        core_hp -= dmg;
                        if (core_hp <= 0) { cause = sh.kind; return n - 1; }
                        break;
                    }
                    int id = idx3(c.x, c.y, c.z);
                    if (g.type[id] != 0) {
                        if (dmg < g.hp[id]) { g.hp[id] -= (int16_t)dmg; break; }
                        else { dmg -= g.hp[id]; g.type[id] = 0; g.hp[id] = 0; g.enforce_support(); if (dmg <= 0) break; }
                    }
                }
            } else {
                for (const auto& c : sh.path) {
                    if (is_core(c.x, c.y, c.z)) break;
                    int id = idx3(c.x, c.y, c.z);
                    if (g.type[id] != 0) {
                        if (g.type[id] == 1) {
                            int q[8], h = 0, t = 0; q[t++] = id; g.type[id] = 0; g.hp[id] = 0;
                            while (h < t && t < 8) {
                                int uid = q[h++], ux = uid % 24, uy = (uid / 24) % 24, uz = uid / 576;
                                for (int d = 0; d < 6; ++d) {
                                    int nx = ux + fdx[d], ny = uy + fdy[d], nz = uz + fdz[d];
                                    if (in_grid(nx, ny, nz)) {
                                        int nid = idx3(nx, ny, nz);
                                        if (g.type[nid] == 1) { g.type[nid] = 0; g.hp[nid] = 0; q[t++] = nid; if (t == 8) break; }
                                    }
                                }
                            }
                            g.enforce_support();
                        }
                        break;
                    }
                }
            }
        }
        if (n < 40 && coins > 0) {
            for (const auto& b : fort) {
                int id = idx3(b.x, b.y, b.z);
                if (g.type[id] != 0) continue;
                int c = block_cost(b.type);
                if (coins < c) continue;
                if (b.z == 0 || is_top_of_core(b.x, b.y, b.z) || g.type[idx3(b.x, b.y, b.z - 1)] != 0) {
                    coins -= c; g.type[id] = (uint8_t)b.type; g.hp[id] = (int16_t)block_max_hp(b.type);
                }
            }
        }
    }
    cause = -1; return 40;
}

void eval_fort(const std::string& name, const std::vector<BlockSpec>& fort, const std::vector<PrecomputedSiege>& sieges) {
    int cost = 0;
    if (!check_valid(fort, cost)) {
        std::cout << name << ": INVALID (cost=" << cost << ")\n";
        return;
    }
    double sum = 0; int bk = 0, rk = 0;
    for (const auto& s : sieges) {
        int cause = -1;
        sum += sim_one(fort, cost, s, cause);
        if (cause == 0) bk++; else if (cause == 2) rk++;
    }
    std::cout << std::left << std::setw(38) << name
              << " Cost=" << std::setw(4) << cost
              << " Rep=" << std::setw(4) << (1000 - cost)
              << " Mean=" << std::fixed << std::setprecision(3) << (sum / sieges.size())
              << " (B=" << bk << " R=" << rk << ")\n";
}

int ring_of(int x, int y) {
    return std::max(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2;
}

int main() {
    const int NS = 300;
    std::vector<PrecomputedSiege> sieges(NS);
    for (int i = 0; i < NS; ++i) generate_siege(90001ULL + i * 7919ULL, sieges[i]);

    // Family A: Pure repairable R3 tower + R0 core cap + outer z=0 ram field
    for (int h0 : {3, 4, 5}) {
        for (int h3 : {6, 7, 8}) {
            for (int ram_max_r : {8, 10}) {
                for (int mat_mode : {0, 1, 2}) { // 0=stone wall + checker z0, 1=3D checker wall + stone skin, 2=wood/stone mix
                    std::vector<BlockSpec> f;
                    // Priority 1: R0 core cap (bottom to top)
                    for (int z = 2; z <= h0; ++z)
                        for (int x = 11; x <= 12; ++x)
                            for (int y = 11; y <= 12; ++y) {
                                int t = (z == h0) ? 2 : ((mat_mode == 1 && (x + y + z) % 2 == 0) ? 1 : 2);
                                f.push_back({x, y, z, t});
                            }
                    // Priority 2: R3 wall (bottom to top)
                    for (int z = 0; z <= h3; ++z) {
                        for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y) {
                            if (ring_of(x, y) == 3) {
                                int t = 2;
                                if (mat_mode == 1 && z < h3 && z > 0 && (x + y + z) % 2 == 0) t = 1;
                                if (mat_mode == 2 && (x + y + z) % 2 == 0) t = 1;
                                f.push_back({x, y, z, t});
                            }
                        }
                    }
                    // Priority 3: Ram field z=0 from r=4..ram_max_r
                    for (int r = 4; r <= ram_max_r; ++r) {
                        for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y) {
                            if (ring_of(x, y) == r) {
                                if (mat_mode == 0) {
                                    // Checkerboard wood+empty or stone+wood
                                    if ((x + y) % 2 == 0) f.push_back({x, y, 0, 1});
                                    else if (r <= 6) f.push_back({x, y, 0, 2});
                                } else if (mat_mode == 1) {
                                    if ((x + y) % 2 == 0) f.push_back({x, y, 0, 1});
                                    else f.push_back({x, y, 0, 2});
                                } else {
                                    if ((x + y) % 2 == 0) f.push_back({x, y, 0, 1});
                                }
                            }
                        }
                    }
                    int c = 0;
                    if (check_valid(f, c) && c <= 900) {
                        eval_fort("FamA_h0=" + std::to_string(h0) + "_h3=" + std::to_string(h3) +
                                  "_rr=" + std::to_string(ram_max_r) + "_m=" + std::to_string(mat_mode), f, sieges);
                    }
                }
            }
        }
    }

    // Family B: Tight collar with z=1 bridge (iron or stone at z=1 r=1..2) + repairable z=2..h1 on r=1 + r=0 cap + z=0 ram rings
    for (int z1_mat : {2, 3}) { // 2=stone, 3=iron on z=1 overhang
        for (int h0 : {4, 5}) {
            for (int h1 : {3, 4, 5}) {
                for (int h2 : {1, 2, 3}) {
                    for (int ram_mode : {0, 1, 2}) {
                        std::vector<BlockSpec> f;
                        // 1. Support pillars at r=3 (non-corners 16 cells, or all 28 cells) z=0,1
                        for (int z = 0; z <= 2; ++z) {
                            for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y) {
                                if (ring_of(x, y) == 3) {
                                    if (z == 0) f.push_back({x, y, 0, 2});
                                    else if (z == 1 && !( (x==8||x==15) && (y==8||y==15) )) f.push_back({x, y, 1, z1_mat});
                                    else if (z == 2 && h2 >= 2 && !( (x==8||x==15) && (y==8||y==15) )) f.push_back({x, y, 2, 2});
                                }
                            }
                        }
                        // 2. Overhang bridge at z=1: r=2 (16 non-corners) and r=1 (12 cells)
                        for (int x = 9; x <= 14; ++x) for (int y = 9; y <= 14; ++y) {
                            if (ring_of(x, y) == 2 && !((x==9||x==14) && (y==9||y==14))) {
                                f.push_back({x, y, 1, z1_mat});
                            }
                        }
                        for (int x = 10; x <= 13; ++x) for (int y = 10; y <= 13; ++y) {
                            if (ring_of(x, y) == 1) {
                                f.push_back({x, y, 1, z1_mat});
                            }
                        }
                        // 3. Core cap r=0 z=2..h0
                        for (int z = 2; z <= h0; ++z)
                            for (int x = 11; x <= 12; ++x) for (int y = 11; y <= 12; ++y)
                                f.push_back({x, y, z, 2});
                        // 4. Tight hood r=1 z=2..h1
                        for (int z = 2; z <= h1; ++z)
                            for (int x = 10; x <= 13; ++x) for (int y = 10; y <= 13; ++y)
                                if (ring_of(x, y) == 1)
                                    f.push_back({x, y, z, (z < h1 && (x+y+z)%2==0) ? 1 : 2});
                        // 5. Optional r=2 z=2..h2
                        for (int z = 2; z <= h2; ++z)
                            for (int x = 9; x <= 14; ++x) for (int y = 9; y <= 14; ++y)
                                if (ring_of(x, y) == 2 && !((x==9||x==14) && (y==9||y==14)))
                                    f.push_back({x, y, z, (z < h2 && (x+y+z)%2==0) ? 1 : 2});
                        // 6. Ground ram defense r=4..10 at z=0
                        for (int r = 4; r <= 10; ++r) {
                            for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y) {
                                if (ring_of(x, y) == r) {
                                    if (ram_mode == 0 && (x + y) % 2 == 0) f.push_back({x, y, 0, 1});
                                    else if (ram_mode == 1) f.push_back({x, y, 0, ((x + y) % 2 == 0) ? 1 : (r <= 6 ? 2 : 0)});
                                    else if (ram_mode == 2 && r <= 8) f.push_back({x, y, 0, 2});
                                }
                            }
                        }
                        // Remove type 0
                        f.erase(std::remove_if(f.begin(), f.end(), [](const BlockSpec& b){ return b.type == 0; }), f.end());
                        int c = 0;
                        if (check_valid(f, c) && c <= 950) {
                            eval_fort("FamB_z1=" + std::to_string(z1_mat) + "_h0=" + std::to_string(h0) +
                                      "_h1=" + std::to_string(h1) + "_h2=" + std::to_string(h2) + "_rm=" + std::to_string(ram_mode), f, sieges);
                        }
                    }
                }
            }
        }
    }
    return 0;
}
