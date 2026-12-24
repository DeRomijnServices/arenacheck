#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>

struct BlockSpec { int x, y, z, type; };
static inline int block_cost(int t) { return t == 1 ? 1 : (t == 2 ? 3 : 14); }
static inline int block_max_hp(int t) { return t == 1 ? 30 : (t == 2 ? 80 : 240); }
static inline int idx3(int x, int y, int z) { return (z * 24 + y) * 24 + x; }
static inline bool in_grid(int x, int y, int z) { return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10; }
static inline bool is_core(int x, int y, int z) { return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1); }
static inline bool is_top_of_core(int x, int y, int z) { return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12); }
static inline int ring_of(int x, int y) { return std::max(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2; }
static inline int min_d_of(int x, int y) { return std::min(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2; }

struct GridState {
    uint8_t type[5760]; int16_t hp[5760]; uint8_t dist[5760];
    void clear() { std::fill(type, type + 5760, 0); std::fill(hp, hp + 5760, 0); }
    int enforce_support() {
        std::fill(dist, dist + 5760, 255);
        int q0[5760], q1[5760], q2[5760]; int n0 = 0, n1 = 0, n2 = 0;
        for (int i = 0; i < 576; ++i) if (type[i] != 0) { dist[i] = 0; q0[n0++] = i; }
        for (int y = 11; y <= 12; ++y) for (int x = 11; x <= 12; ++x) {
            int idc = idx3(x, y, 2);
            if (type[idc] != 0 && dist[idc] > 0) { dist[idc] = 0; q0[n0++] = idc; }
        }
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        auto expand = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
            for (int i = 0; i < nc; ++i) {
                int id = qc[i]; if (dist[id] != dc) continue;
                int x = id % 24, y = (id / 24) % 24, z = id / 576;
                if (z + 1 < 10) { int uid = id + 576; if (type[uid] != 0 && dist[uid] > dc) { dist[uid] = dc; qc[nc++] = uid; } }
                if (qn) for (int d = 0; d < 4; ++d) {
                    int nx = x + dx[d], ny = y + dy[d];
                    if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                        int nid = idx3(nx, ny, z);
                        if (type[nid] != 0 && dist[nid] > dc + 1) { dist[nid] = dc + 1; qn[(*nn)++] = nid; }
                    }
                }
            }
        };
        expand(q0, n0, q1, &n1, 0); expand(q1, n1, q2, &n2, 1); expand(q2, n2, nullptr, nullptr, 2);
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
            double sd = std::sqrt(disc), t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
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
        if (n % 3 == 0) for (int i = 0; i < 2; ++i) {
            Shot sh{2, {}}; double x0, y0; sample_edge(x0, y0);
            trace_ram(x0, y0, ram_t(rng), ram_t(rng), sh.path);
            w.push_back(std::move(sh));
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

int main() {
    const int NS = 300;
    std::vector<PrecomputedSiege> sieges(NS);
    for (int i = 0; i < NS; ++i) generate_siege(90001ULL + i * 7919ULL, sieges[i]);

    double best_mean = 0;

    // Sweep compact tight hood + targeted orthogonal/tapered ram shield + repair pool
    for (int h0 : {3, 4, 5}) {
        for (int h1 : {3, 4, 5}) {
            for (int h2 : {2, 3, 4}) {
                for (int h3 : {2, 3, 4}) {
                    for (int hood_mat : {0, 1, 2}) {
                        // 0: z=1 stone, interior 3D checker wood/stone, top layer stone
                        // 1: z=1 stone, all wood except top/outer shell stone
                        // 2: all stone hood
                        for (int ram_cfg : {0, 1, 2, 3, 4}) {
                            uint8_t cell[24][24][10] = {};

                            // 1) Core cap r=0: z=2..h0
                            for (int z = 2; z <= h0; ++z)
                                for (int x = 11; x <= 12; ++x) for (int y = 11; y <= 12; ++y) {
                                    int t = 2;
                                    if (hood_mat == 0 && z < h0 && (x + y + z) % 2 == 0) t = 1;
                                    if (hood_mat == 1 && z < h0) t = ((x + y + z) % 2 == 0) ? 1 : 2;
                                    cell[x][y][z] = t;
                                }

                            // 2) r=1 (12 cells): z=1..h1
                            for (int x = 10; x <= 13; ++x) for (int y = 10; y <= 13; ++y) if (ring_of(x, y) == 1) {
                                for (int z = 1; z <= h1; ++z) {
                                    int t = 2;
                                    if (z == 1) t = 2; // foundation stone
                                    else if (hood_mat == 0 && z < h1 && (x + y + z) % 2 == 0) t = 1;
                                    else if (hood_mat == 1 && z < h1) t = 1; // wood under stone cap!
                                    cell[x][y][z] = t;
                                }
                            }

                            // 3) r=2 (16 non-corner cells, or all 20): z=1..h2
                            for (int x = 9; x <= 14; ++x) for (int y = 9; y <= 14; ++y) if (ring_of(x, y) == 2) {
                                if (min_d_of(x, y) <= 1) { // 16 non-corners
                                    for (int z = 1; z <= h2; ++z) {
                                        int t = 2;
                                        if (z == 1) t = 2;
                                        else if (hood_mat == 0 && z < h2 && (x + y + z) % 2 == 0) t = 1;
                                        else if (hood_mat == 1 && z < h2) t = ((x + y + z) % 2 == 0) ? 1 : 2;
                                        cell[x][y][z] = t;
                                    }
                                }
                            }

                            // 4) r=3 pillars supporting r=2 (16 non-corners z=0..h3, corners z=0 for ram)
                            for (int x = 8; x <= 15; ++x) for (int y = 8; y <= 15; ++y) if (ring_of(x, y) == 3) {
                                cell[x][y][0] = 2; // full ring z=0 stone for ram + support
                                if (min_d_of(x, y) <= 1) {
                                    for (int z = 1; z <= h3; ++z) {
                                        int t = 2;
                                        if (z > 1 && hood_mat != 2 && z < h3 && (x + y + z) % 2 == 0) t = 1;
                                        cell[x][y][z] = t;
                                    }
                                } else {
                                    // md == 2 or 3 on r=3: maybe z=1..2 too?
                                    if (min_d_of(x, y) == 2 && h3 >= 3) {
                                        cell[x][y][1] = 2;
                                        cell[x][y][2] = 2;
                                    }
                                }
                            }

                            // 5) Targeted Ground Ram Shield at z=0 (r=4..10)
                            for (int r = 4; r <= 10; ++r) {
                                for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y) if (ring_of(x, y) == r) {
                                    int md = min_d_of(x, y);
                                    if (ram_cfg == 0) {
                                        // r=4,5 full ring checker stone/wood; r=6..10 orthogonal band (md <= r/2 + 1) wood/checker
                                        if (r <= 5) cell[x][y][0] = ((x + y) % 2 == 0) ? 2 : 1;
                                        else if (md <= 4 && (x + y) % 2 == 0) cell[x][y][0] = 1;
                                    } else if (ram_cfg == 1) {
                                        // r=4,5,6 stone on orthogonal (md<=3), checker wood elsewhere; r=7..10 wood firebreak strips
                                        if (r <= 5) cell[x][y][0] = (md <= 2) ? 2 : 1;
                                        else if (r <= 8 && md <= 4) cell[x][y][0] = ((x + y) % 2 == 0) ? 2 : 1;
                                        else if (md <= 5 && (x + y) % 2 == 0) cell[x][y][0] = 1;
                                    } else if (ram_cfg == 2) {
                                        // Solid wood with every 3rd cell stone firebreak, tapered corners!
                                        if (r <= 6 || md <= (12 - r)) {
                                            cell[x][y][0] = ((x + 2 * y) % 4 == 0) ? 2 : 1;
                                        }
                                    } else if (ram_cfg == 3) {
                                        // Super cheap high-HP wood+firebreak across r=4..10 tapered
                                        if (r <= 5 || md <= (13 - r)) {
                                            if ((x + y) % 2 == 0) cell[x][y][0] = (r <= 5 ? 2 : 1);
                                            else cell[x][y][0] = 1;
                                        }
                                    } else if (ram_cfg == 4) {
                                        // Dense stone inner rings r=4,5 + checker wood r=6..10
                                        if (r == 4) cell[x][y][0] = 2;
                                        else if (r == 5) cell[x][y][0] = ((x + y) % 2 == 0) ? 2 : 1;
                                        else if (md <= (13 - r)) cell[x][y][0] = ((x + y) % 2 == 0) ? 1 : 0;
                                    }
                                }
                            }

                            // Order blocks carefully for repair priority!
                            // Priority order:
                            // 1) Support columns at r=3 (md<=1) z=0,1 and r=0 z=2..h0 and r=1 z=2..h1 and r=2 z=2..h2
                            // 2) Inner ram rings r=3,4,5 z=0
                            // 3) Upper hood r=3 z>=2
                            // 4) Outer ram rings r=6..10 z=0
                            std::vector<BlockSpec> fort;
                            auto push_col = [&](int x, int y, int zmin, int zmax) {
                                for (int z = zmin; z <= zmax; ++z) {
                                    if (cell[x][y][z] != 0) {
                                        fort.push_back({x, y, z, cell[x][y][z]});
                                        cell[x][y][z] = 0;
                                    }
                                }
                            };
                            // Core cap first
                            for (int x = 11; x <= 12; ++x) for (int y = 11; y <= 12; ++y) push_col(x, y, 2, 9);
                            // r=1 hood
                            for (int x = 10; x <= 13; ++x) for (int y = 10; y <= 13; ++y) if (ring_of(x,y)==1) push_col(x, y, 1, 9);
                            // r=3 support base z=0,1,2..9
                            for (int x = 8; x <= 15; ++x) for (int y = 8; y <= 15; ++y) if (ring_of(x,y)==3) push_col(x, y, 0, 9);
                            // r=2 hood
                            for (int x = 9; x <= 14; ++x) for (int y = 9; y <= 14; ++y) if (ring_of(x,y)==2) push_col(x, y, 1, 9);
                            // Ram rings inner to outer r=4..10
                            for (int r = 4; r <= 10; ++r)
                                for (int x = 0; x < 24; ++x) for (int y = 0; y < 24; ++y)
                                    if (ring_of(x,y)==r) push_col(x, y, 0, 9);

                            int cost = 0;
                            if (!check_valid(fort, cost)) continue;
                            double sum = 0; int bk = 0, rk = 0;
                            for (const auto& s : sieges) {
                                int cause = -1;
                                sum += sim_one(fort, cost, s, cause);
                                if (cause == 0) bk++; else if (cause == 2) rk++;
                            }
                            double mean = sum / NS;
                            if (mean > best_mean - 0.5 && mean > 8.5) {
                                if (mean > best_mean) best_mean = mean;
                                std::cout << std::fixed << std::setprecision(3) << mean
                                          << " h0=" << h0 << " h1=" << h1 << " h2=" << h2 << " h3=" << h3
                                          << " hm=" << hood_mat << " rc=" << ram_cfg
                                          << " Cost=" << cost << " Rep=" << (1000 - cost)
                                          << " (B=" << bk << " R=" << rk << ")\n";
                            }
                        }
                    }
                }
            }
        }
    }
    return 0;
}
