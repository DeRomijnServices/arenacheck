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

struct BlockSpec {
    int x, y, z, type;
    int prio;
};

static inline int block_cost(int t) { return t == 1 ? 1 : (t == 2 ? 3 : 14); }
static inline int block_max_hp(int t) { return t == 1 ? 30 : (t == 2 ? 80 : 240); }
static inline int idx3(int x, int y, int z) { return (z * 24 + y) * 24 + x; }
static inline bool in_grid(int x, int y, int z) { return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10; }
static inline bool is_core(int x, int y, int z) { return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1); }
static inline bool is_top_of_core(int x, int y, int z) { return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12); }
static inline int ring_of(int x, int y) { return std::max(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2; }
static inline int min_d_of(int x, int y) { return std::min(std::abs(2 * x - 23), std::abs(2 * y - 23)) / 2; }

// Fast sparse fort representation for simulation!
struct CompiledFort {
    int n; // number of blocks in fort (<= 1000)
    int init_cost;
    int16_t cell_id[1000];
    uint8_t btype[1000];
    int16_t max_hp[1000];
    uint8_t bcost[1000];
    int16_t below_slot[1000]; // -2 if ground or top_of_core, -1 if air/never block below, >=0 slot index of (x,y,z-1)
    int16_t up_slot[1000];    // -1 or slot index of (x,y,z+1)
    int16_t side_slot[1000][4]; // -1 or slot index of 4 horizontal neighbors
    uint8_t is_root[1000];    // 1 if z==0 or top_of_core
    uint8_t has_dep[1000];    // 1 if up_slot>=0 or any side_slot>=0 at z>=1
    int16_t grid_to_slot[5760];
};

bool compile_and_validate(const std::vector<BlockSpec>& blocks, CompiledFort& cf) {
    if (blocks.empty() || blocks.size() > 1000) return false;
    std::fill(cf.grid_to_slot, cf.grid_to_slot + 5760, -1);
    cf.n = (int)blocks.size();
    cf.init_cost = 0;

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
        if (cf.is_root[i]) cf.below_slot[i] = -2;
        else cf.below_slot[i] = cf.grid_to_slot[idx3(b.x, b.y, b.z - 1)];

        cf.up_slot[i] = (b.z + 1 < 10) ? cf.grid_to_slot[idx3(b.x, b.y, b.z + 1)] : -1;
        bool dep = (cf.up_slot[i] >= 0);
        for (int d = 0; d < 4; ++d) {
            int nx = b.x + dx[d], ny = b.y + dy[d];
            if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                int16_t s = cf.grid_to_slot[idx3(nx, ny, b.z)];
                cf.side_slot[i][d] = s;
                if (s >= 0 && b.z > 0) dep = true;
            } else {
                cf.side_slot[i][d] = -1;
            }
        }
        cf.has_dep[i] = dep ? 1 : 0;
    }

    // Check initial support over slots 0..n-1
    uint8_t dist[1000];
    std::fill(dist, dist + cf.n, 255);
    int q0[1000], q1[1000], q2[1000];
    int n0 = 0, n1 = 0, n2 = 0;
    for (int i = 0; i < cf.n; ++i) {
        if (cf.is_root[i]) { dist[i] = 0; q0[n0++] = i; }
    }
    auto expand = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
        for (int i = 0; i < nc; ++i) {
            int u = qc[i];
            if (dist[u] != dc) continue;
            int16_t up = cf.up_slot[u];
            if (up >= 0 && dist[up] > dc) { dist[up] = dc; qc[nc++] = up; }
            if (qn) {
                for (int d = 0; d < 4; ++d) {
                    int16_t v = cf.side_slot[u][d];
                    if (v >= 0 && dist[v] > dc + 1) { dist[v] = dc + 1; qn[(*nn)++] = v; }
                }
            }
        }
    };
    expand(q0, n0, q1, &n1, 0);
    expand(q1, n1, q2, &n2, 1);
    expand(q2, n2, nullptr, nullptr, 2);
    for (int i = 0; i < cf.n; ++i) if (dist[i] > 2) return false;
    return true;
}

struct FastShot {
    uint8_t kind; // 0=boulder, 1=fire, 2=ram
    uint8_t len;
    int16_t cells[48]; // -1 for core, else idx3(x,y,z)
};
struct FastSiege {
    std::vector<FastShot> waves[41];
};

void trace_parabola_fast(double x0, double y0, double xt, double yt, double h_mid, FastShot& sh) {
    sh.len = 0;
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
    int16_t last = -999;
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy), iz = (int)std::floor((a * tm + b) * tm + c);
        if (in_grid(ix, iy, iz)) {
            int16_t cid = is_core(ix, iy, iz) ? -1 : (int16_t)idx3(ix, iy, iz);
            if (cid != last) {
                sh.cells[sh.len++] = cid;
                last = cid;
                if (cid == -1 || sh.len == 48) break; // stops at core anyway!
            }
        }
    }
}

void trace_ram_fast(double x0, double y0, double xt, double yt, FastShot& sh) {
    sh.len = 0;
    double ts[64]; int nt = 0; ts[nt++] = 0.0; ts[nt++] = 1.0;
    double dx = xt - x0, dy = yt - y0;
    if (std::abs(dx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / dx; if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t; }
    if (std::abs(dy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / dy; if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t; }
    std::sort(ts, ts + nt);
    int16_t last = -999;
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy);
        if (in_grid(ix, iy, 0)) {
            int16_t cid = is_core(ix, iy, 0) ? -1 : (int16_t)idx3(ix, iy, 0);
            if (cid != last) {
                sh.cells[sh.len++] = cid;
                last = cid;
                if (cid == -1 || sh.len == 48) break;
            }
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
    int16_t hp[1000];
    std::copy(cf.max_hp, cf.max_hp + cf.n, hp);
    uint8_t dist[1000];
    int q0[1000], q1[1000], q2[1000];

    auto check_sup = [&]() {
        std::fill(dist, dist + cf.n, 255);
        int n0 = 0, n1 = 0, n2 = 0;
        for (int i = 0; i < cf.n; ++i) {
            if (hp[i] > 0 && cf.is_root[i]) { dist[i] = 0; q0[n0++] = i; }
        }
        auto expand = [&](int* qc, int& nc, int* qn, int* nn, uint8_t dc) {
            for (int i = 0; i < nc; ++i) {
                int u = qc[i];
                if (dist[u] != dc) continue;
                int16_t up = cf.up_slot[u];
                if (up >= 0 && hp[up] > 0 && dist[up] > dc) { dist[up] = dc; qc[nc++] = up; }
                if (qn) {
                    for (int d = 0; d < 4; ++d) {
                        int16_t v = cf.side_slot[u][d];
                        if (v >= 0 && hp[v] > 0 && dist[v] > dc + 1) { dist[v] = dc + 1; qn[(*nn)++] = v; }
                    }
                }
            }
        };
        expand(q0, n0, q1, &n1, 0);
        expand(q1, n1, q2, &n2, 1);
        expand(q2, n2, nullptr, nullptr, 2);
        for (int i = 0; i < cf.n; ++i) if (hp[i] > 0 && dist[i] > 2) hp[i] = 0;
    };

    // Fire neighbor slots in exact order: up, +x, -x, +y, -y, down
    // Notice side_slot is +x(0), -x(1), +y(2), -y(3), up is up_slot, down is below_slot (>=0)!
    int coins = 1000 - cf.init_cost;
    int core_hp = 100;

    for (int n = 1; n <= 40; ++n) {
        int bd = 60 + 6 * n, rd = 200 + 20 * n;
        for (const auto& sh : siege.waves[n]) {
            if (sh.kind != 1) {
                int dmg = (sh.kind == 0) ? bd : rd;
                for (int k = 0; k < sh.len; ++k) {
                    int16_t cid = sh.cells[k];
                    if (cid == -1) {
                        core_hp -= dmg;
                        if (core_hp <= 0) return n - 1;
                        break;
                    }
                    int16_t s = cf.grid_to_slot[cid];
                    if (s >= 0 && hp[s] > 0) {
                        if (dmg < hp[s]) { hp[s] -= (int16_t)dmg; break; }
                        else {
                            dmg -= hp[s];
                            hp[s] = 0;
                            if (cf.has_dep[s]) check_sup();
                            if (dmg <= 0) break;
                        }
                    }
                }
            } else {
                for (int k = 0; k < sh.len; ++k) {
                    int16_t cid = sh.cells[k];
                    if (cid == -1) break;
                    int16_t s = cf.grid_to_slot[cid];
                    if (s >= 0 && hp[s] > 0) {
                        if (cf.btype[s] == 1) {
                            int fq[8], fh = 0, ft = 0;
                            fq[ft++] = s;
                            hp[s] = 0;
                            bool any_dep = cf.has_dep[s];
                            while (fh < ft && ft < 8) {
                                int u = fq[fh++];
                                int16_t nb[6] = {
                                    cf.up_slot[u],
                                    cf.side_slot[u][0], cf.side_slot[u][1],
                                    cf.side_slot[u][2], cf.side_slot[u][3],
                                    cf.below_slot[u]
                                };
                                for (int d = 0; d < 6; ++d) {
                                    int16_t v = nb[d];
                                    if (v >= 0 && hp[v] > 0 && cf.btype[v] == 1) {
                                        hp[v] = 0;
                                        any_dep = any_dep || cf.has_dep[v];
                                        fq[ft++] = v;
                                        if (ft == 8) break;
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
                if (hp[i] > 0) continue;
                if (coins < cf.bcost[i]) continue;
                int16_t bs = cf.below_slot[i];
                if (bs == -2 || (bs >= 0 && hp[bs] > 0)) {
                    coins -= cf.bcost[i];
                    hp[i] = cf.max_hp[i];
                }
            }
        }
    }
    return 40;
}

// Orbit representation:
// u in 0..11 (ring), v in 0..u (min_d), z in 0..8
// Valid orbits:
// - z == 0: u in 3..11, v in 0..u
// - z in 1..8: u in 0..5, v in 0..u (skip core u==0, z==1)
// Material modes per orbit:
// 0 = empty
// 1 = wood (all)
// 2 = stone (all)
// 3 = iron (all)
// 4 = checker wood ((x+y+z)%2 == 0 ? wood : empty)
// 5 = checker stone ((x+y+z)%2 == 1 ? stone : empty)
// 6 = checker wood/stone ((x+y+z)%2 == 0 ? wood : stone)

struct OrbitDef {
    int u, v, z;
    std::vector<std::pair<int, int>> cells;
};

struct Genome {
    std::vector<uint8_t> mat;
    std::vector<int> prio; // lower prio value -> earlier in fort.json (within z constraint!)
};

void build_orbits(std::vector<OrbitDef>& orbits) {
    orbits.clear();
    for (int z = 0; z <= 7; ++z) {
        for (int u = 0; u <= 11; ++u) {
            if (z == 0 && u < 3) continue;
            if (z >= 1 && u > 5) continue;
            if (z == 1 && u == 0) continue; // core
            for (int v = 0; v <= u; ++v) {
                OrbitDef od{u, v, z, {}};
                for (int x = 0; x < 24; ++x) {
                    for (int y = 0; y < 24; ++y) {
                        if (ring_of(x, y) == u && min_d_of(x, y) == v) {
                            od.cells.push_back({x, y});
                        }
                    }
                }
                orbits.push_back(std::move(od));
            }
        }
    }
}

void decode_genome(const Genome& g, const std::vector<OrbitDef>& orbits, std::vector<BlockSpec>& out) {
    int cell_t[24][24][10] = {};
    int cell_p[24][24][10] = {};
    for (size_t i = 0; i < orbits.size(); ++i) {
        uint8_t m = g.mat[i];
        if (m == 0) continue;
        int z = orbits[i].z;
        for (auto [x, y] : orbits[i].cells) {
            int par = (x + y + z) & 1;
            int t = 0;
            if (m == 1) t = 1;
            else if (m == 2) t = 2;
            else if (m == 3) t = 3;
            else if (m == 4) t = (par == 0) ? 1 : 0;
            else if (m == 5) t = (par == 1) ? 2 : 0;
            else if (m == 6) t = (par == 0) ? 1 : 2;
            if (t != 0) {
                cell_t[x][y][z] = t;
                cell_p[x][y][z] = g.prio[i];
            }
        }
    }
    out.clear();
    // Enforce monotonic prio in each column so z0 < z1 whenever both exist!
    for (int x = 0; x < 24; ++x) {
        for (int y = 0; y < 24; ++y) {
            int cur_p = -1000000;
            for (int z = 0; z < 10; ++z) {
                if (cell_t[x][y][z] != 0) {
                    int p = std::max(cell_p[x][y][z], cur_p + 1);
                    cur_p = p;
                    out.push_back({x, y, z, cell_t[x][y][z], p});
                }
            }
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
    std::ofstream f(path);
    f << "{\"blocks\": [\n";
    for (size_t i = 0; i < fort.size(); ++i) {
        const char* tn = (fort[i].type == 1) ? "wood" : (fort[i].type == 2 ? "stone" : "iron");
        f << "  {\"x\": " << fort[i].x << ", \"y\": " << fort[i].y << ", \"z\": " << fort[i].z
          << ", \"type\": \"" << tn << "\"}" << (i + 1 < fort.size() ? "," : "") << "\n";
    }
    f << "]}\n";
}

int main() {
    std::vector<OrbitDef> orbits;
    build_orbits(orbits);
    std::cout << "Total D4 orbits: " << orbits.size() << "\n";

    const int N_TRAIN = 250;
    const int N_VAL = 1000;
    std::vector<FastSiege> train_sieges(N_TRAIN), val_sieges(N_VAL);
    for (int i = 0; i < N_TRAIN; ++i) gen_fast_siege(314159ULL + i * 104729ULL, train_sieges[i]);
    for (int i = 0; i < N_VAL; ++i) gen_fast_siege(27182818ULL + i * 1299709ULL, val_sieges[i]);

    auto eval_set = [&](const CompiledFort& cf, const std::vector<FastSiege>& sset) -> double {
        long long tot = 0;
        for (const auto& s : sset) tot += sim_fast(cf, s);
        return (double)tot / sset.size();
    };

    // Create 3 diverse starting genomes!
    auto make_seed_genome = [&](int variant) -> Genome {
        Genome g;
        g.mat.assign(orbits.size(), 0);
        g.prio.assign(orbits.size(), 0);
        for (size_t i = 0; i < orbits.size(); ++i) {
            int u = orbits[i].u, v = orbits[i].v, z = orbits[i].z;
            // Default priority: inner rings & lower z first!
            g.prio[i] = u * 100 + z * 10 + v;
            if (variant == 0) {
                // Lean tight hood (Cost ~ 480, huge repair pool ~ 520!)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = (z == 4 ? 2 : 6);
                if (u == 1 && z == 1 && v == 0) g.mat[i] = 2; // only 8 face cells at z=1!
                if (u == 1 && z >= 2 && z <= 3) g.mat[i] = (z == 3 ? 2 : 1);
                if (u == 2 && z == 1 && v == 0) g.mat[i] = 2; // 8 bridge cells
                if (u == 2 && z == 2 && v == 0) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && (z == 1 || z == 2) && v == 0) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 9 && (u * u + v * v <= 85)) {
                    g.mat[i] = (u == 4) ? 6 : 4;
                }
            } else if (variant == 1) {
                // Our v2 winner (9.12 mean)
                if (u == 0 && z >= 2 && z <= 4) g.mat[i] = 2;
                if (u == 1 && z >= 1 && z <= 4) g.mat[i] = 2;
                if (u == 2 && v <= 1 && z >= 1 && z <= 3) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v <= 1 && z >= 1 && z <= 2) g.mat[i] = 2;
                if (z == 0 && u == 4) g.mat[i] = 2;
                if (z == 0 && u == 5) g.mat[i] = 6;
                if (z == 0 && u >= 6 && u <= 10 && v <= (13 - u)) g.mat[i] = 4;
            } else {
                // Iron-supported ultra-compact core shell + cheap wood ram disk
                if (u == 0 && z >= 2 && z <= 3) g.mat[i] = 2;
                if (u == 1 && v == 0 && z == 1) g.mat[i] = 3; // 8 iron at r=1 z=1!
                if (u == 1 && z >= 2 && z <= 3) g.mat[i] = 2;
                if (u == 2 && v == 0 && z == 1) g.mat[i] = 2;
                if (u == 2 && v == 0 && z == 2) g.mat[i] = 2;
                if (u == 3 && z == 0) g.mat[i] = 2;
                if (u == 3 && v == 0 && (z == 1 || z == 2)) g.mat[i] = 2;
                if (z == 0 && u >= 4 && u <= 10 && (u * u + v * v <= 102)) g.mat[i] = 4;
            }
        }
        return g;
    };

    unsigned int n_threads = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    std::cout << "Running parallel SA across " << n_threads << " threads for 35 seconds...\n";

    std::vector<Genome> best_genomes(n_threads);
    std::vector<double> best_scores(n_threads, 0.0);

    auto start_time = std::chrono::steady_clock::now();
    std::atomic<long long> total_evals{0};

    std::vector<std::thread> workers;
    for (unsigned int tid = 0; tid < n_threads; ++tid) {
        workers.emplace_back([&, tid]() {
            std::mt19937_64 rng(999111ULL + tid * 13337ULL);
            Genome cur = make_seed_genome(tid % 3);
            std::vector<BlockSpec> blocks;
            CompiledFort cf;
            decode_genome(cur, orbits, blocks);
            double cur_sc = 0.0;
            if (compile_and_validate(blocks, cf)) {
                cur_sc = eval_set(cf, train_sieges);
            }
            Genome local_best = cur;
            double local_best_sc = cur_sc;

            std::uniform_int_distribution<size_t> orb_dist(0, orbits.size() - 1);
            std::uniform_int_distribution<int> mat_dist(0, 6);
            std::uniform_int_distribution<int> prio_dist(0, 2000);
            std::uniform_real_distribution<double> u01(0.0, 1.0);

            int iter = 0;
            while (true) {
                if ((iter & 31) == 0) {
                    double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
                    if (el > 35.0) break;
                }
                iter++;
                double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
                double temp = 0.25 * std::pow(0.01, el / 35.0);

                Genome cand = cur;
                int move_type = (int)(rng() % 10);
                if (move_type < 6) {
                    // Single orbit material mutation
                    size_t idx = orb_dist(rng);
                    uint8_t nm = (uint8_t)mat_dist(rng);
                    if (nm == 3 && orbits[idx].z == 0 && orbits[idx].u > 3) nm = 2; // avoid silly outer iron
                    cand.mat[idx] = nm;
                } else if (move_type < 8) {
                    // Coupled 2-orbit mutation (e.g. add/remove column or swap budget)
                    size_t i1 = orb_dist(rng), i2 = orb_dist(rng);
                    cand.mat[i1] = (uint8_t)(rng() % 7);
                    if (cand.mat[i1] == 3 && orbits[i1].u > 3) cand.mat[i1] = 0;
                    cand.mat[i2] = (uint8_t)(rng() % 7);
                    if (cand.mat[i2] == 3 && orbits[i2].u > 3) cand.mat[i2] = 0;
                } else {
                    // Priority mutation!
                    size_t idx = orb_dist(rng);
                    cand.prio[idx] = prio_dist(rng);
                }

                decode_genome(cand, orbits, blocks);
                if (!compile_and_validate(blocks, cf)) continue;

                double sc = eval_set(cf, train_sieges);
                total_evals.fetch_add(1, std::memory_order_relaxed);

                if (sc >= cur_sc || u01(rng) < std::exp((sc - cur_sc) / std::max(0.002, temp))) {
                    cur = std::move(cand);
                    cur_sc = sc;
                    if (sc > local_best_sc) {
                        local_best = cur;
                        local_best_sc = sc;
                    }
                }
                // Periodic restart to local_best if drifted too far
                if ((iter % 350) == 0 && cur_sc < local_best_sc - 0.35) {
                    cur = local_best;
                    cur_sc = local_best_sc;
                }
            }
            best_genomes[tid] = local_best;
            best_scores[tid] = local_best_sc;
        });
    }
    for (auto& th : workers) th.join();

    std::cout << "Total valid fort evaluations (x250 sieges each): " << total_evals.load() << "\n";

    int best_tid = 0;
    double best_val = -1.0;
    std::vector<BlockSpec> best_blocks;

    for (unsigned int tid = 0; tid < n_threads; ++tid) {
        std::vector<BlockSpec> bl;
        CompiledFort cf;
        decode_genome(best_genomes[tid], orbits, bl);
        if (compile_and_validate(bl, cf)) {
            double vsc = eval_set(cf, val_sieges);
            std::cout << "Thread " << tid << ": TrainMean=" << std::fixed << std::setprecision(3) << best_scores[tid]
                      << " ValMean(1000)=" << vsc
                      << " Blocks=" << cf.n << " Cost=" << cf.init_cost << " Rep=" << (1000 - cf.init_cost) << "\n";
            if (vsc > best_val) {
                best_val = vsc;
                best_tid = (int)tid;
                best_blocks = bl;
            }
        }
    }

    write_json("cand_opt1.json", best_blocks);
    std::cout << "Saved cand_opt1.json from Thread " << best_tid << " with ValMean=" << best_val << "\n";
    return 0;
}
