#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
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

bool load_fort(const std::string& path, std::vector<BlockSpec>& out) {
    std::ifstream f(path); if (!f) return false;
    std::stringstream ss; ss << f.rdbuf(); std::string s = ss.str();
    size_t pos = s.find('['); int idx = 0;
    while (true) {
        size_t ob = s.find('{', pos); if (ob == std::string::npos) break;
        size_t cb = s.find('}', ob); std::string item = s.substr(ob, cb - ob + 1);
        auto gi = [&](const std::string& k) {
            size_t p = item.find(':', item.find("\"" + k + "\"")) + 1;
            while (item[p] == ' ') p++;
            return std::stoi(item.substr(p));
        };
        int t = (item.find("\"wood\"") != std::string::npos) ? 1 : (item.find("\"stone\"") != std::string::npos ? 2 : 3);
        out.push_back({gi("x"), gi("y"), gi("z"), t, idx++});
        pos = cb + 1;
    }
    return true;
}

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

int mode_cell_type(uint8_t m, int x, int y, int z) {
    int par = (x + y + z) & 1;
    int m3 = (x + 2 * y + z) % 3;
    if (m == 1) return 1;
    if (m == 2) return 2;
    if (m == 3) return 3;
    if (m == 4) return (par == 0) ? 1 : 0;
    if (m == 5) return (par == 1) ? 1 : 0;
    if (m == 6) return (par == 0) ? 1 : 2;
    if (m == 7) return (par == 1) ? 1 : 2;
    if (m == 8) return (m3 == 0) ? 2 : 1;
    if (m == 9) return (m3 == 0) ? 0 : 1;
    return 0;
}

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
            int t = mode_cell_type(m, x, y, z);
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
    std::vector<BlockSpec> init_fort;
    load_fort("cand_t5.json", init_fort);
    int grid_t[24][24][10] = {}, grid_p[24][24][10] = {};
    for (const auto& b : init_fort) { grid_t[b.x][b.y][b.z] = b.type; grid_p[b.x][b.y][b.z] = b.prio; }

    Genome cur; cur.mat.assign(orbits.size(), 0); cur.prio.assign(orbits.size(), 100);
    for (size_t i = 0; i < orbits.size(); ++i) {
        int z = orbits[i].z;
        int psum = 0, pcnt = 0;
        for (auto [x, y] : orbits[i].cells) if (grid_t[x][y][z] != 0) { psum += grid_p[x][y][z]; pcnt++; }
        if (pcnt > 0) cur.prio[i] = psum / pcnt;
        else cur.prio[i] = orbits[i].u * 30 + z * 5 + orbits[i].v;

        for (int m = 0; m <= 9; ++m) {
            bool ok = true;
            for (auto [x, y] : orbits[i].cells) {
                if (mode_cell_type((uint8_t)m, x, y, z) != grid_t[x][y][z]) { ok = false; break; }
            }
            if (ok) { cur.mat[i] = (uint8_t)m; break; }
        }
    }

    const int N_TRAIN = 600, N_VAL = 2000;
    std::vector<FastSiege> train_s(N_TRAIN), val_s(N_VAL);
    for (int i = 0; i < N_TRAIN; ++i) gen_fast_siege(1357911ULL + i * 104729ULL, train_s[i]);
    for (int i = 0; i < N_VAL; ++i) gen_fast_siege(24681012ULL + i * 1299709ULL, val_s[i]);

    auto eval_parallel = [&](const CompiledFort& cf, const std::vector<FastSiege>& sset) -> double {
        unsigned int nth = 8;
        std::vector<long long> sums(nth, 0);
        std::vector<std::thread> ths;
        for (unsigned int t = 0; t < nth; ++t) {
            ths.emplace_back([&, t]() {
                long long loc = 0;
                for (size_t i = t; i < sset.size(); i += nth) loc += sim_fast(cf, sset[i]);
                sums[t] = loc;
            });
        }
        for (auto& th : ths) th.join();
        long long tot = 0; for (auto v : sums) tot += v;
        return (double)tot / sset.size();
    };

    // Also evaluate wood-interior variant of cur!
    Genome wood_var = cur;
    for (size_t i = 0; i < orbits.size(); ++i) {
        int u = orbits[i].u, z = orbits[i].z;
        if ((u == 0 && (z == 2 || z == 3)) || (u == 1 && (z == 2 || z == 3))) {
            if (wood_var.mat[i] == 2) wood_var.mat[i] = 6; // checker wood/stone interior!
        }
    }

    std::vector<BlockSpec> bl; CompiledFort cf;
    decode_genome(cur, orbits, bl); compile_and_validate(bl, cf);
    double cur_sc = eval_parallel(cf, train_s);
    std::cout << "Loaded cand_t5: Cost=" << cf.init_cost << " Train(600)=" << cur_sc << " Val(2000)=" << eval_parallel(cf, val_s) << "\n";

    std::vector<BlockSpec> wbl; CompiledFort wcf;
    decode_genome(wood_var, orbits, wbl);
    if (compile_and_validate(wbl, wcf)) {
        double wsc = eval_parallel(wcf, train_s);
        std::cout << "Wood-interior variant: Cost=" << wcf.init_cost << " Train(600)=" << wsc << "\n";
        if (wsc > cur_sc) { cur = wood_var; cur_sc = wsc; }
    }

    // Exact greedy coordinate descent over all 161 orbits (2 passes, <20s total!)
    auto t0 = std::chrono::steady_clock::now();
    for (int pass = 0; pass < 2; ++pass) {
        int improved = 0;
        for (size_t i = 0; i < orbits.size(); ++i) {
            double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (el > 22.0) break;

            uint8_t best_m = cur.mat[i];
            double best_m_sc = cur_sc;
            int best_m_cost = 9999;
            {
                decode_genome(cur, orbits, bl); compile_and_validate(bl, cf);
                best_m_cost = cf.init_cost;
            }

            // Evaluate all 10 modes for orbit i in parallel across 8 threads!
            double mode_sc[10]; int mode_cost[10];
            std::fill(mode_sc, mode_sc + 10, -1.0);
            std::vector<std::thread> ths;
            for (int tid = 0; tid < 8; ++tid) {
                ths.emplace_back([&, tid]() {
                    for (int m = tid; m < 10; m += 8) {
                        if (m == cur.mat[i]) continue;
                        if (m == 3 && orbits[i].u > 2) continue;
                        Genome cand = cur; cand.mat[i] = (uint8_t)m;
                        std::vector<BlockSpec> cbl; CompiledFort ccf;
                        decode_genome(cand, orbits, cbl);
                        if (!compile_and_validate(cbl, ccf)) continue;
                        long long tot = 0;
                        for (const auto& s : train_s) tot += sim_fast(ccf, s);
                        mode_sc[m] = (double)tot / train_s.size();
                        mode_cost[m] = ccf.init_cost;
                    }
                });
            }
            for (auto& th : ths) th.join();

            for (int m = 0; m < 10; ++m) {
                if (mode_sc[m] < 0) continue;
                if (mode_sc[m] > best_m_sc + 1e-9 || (std::abs(mode_sc[m] - best_m_sc) < 1e-9 && mode_cost[m] < best_m_cost)) {
                    best_m_sc = mode_sc[m];
                    best_m = (uint8_t)m;
                    best_m_cost = mode_cost[m];
                }
            }
            if (best_m != cur.mat[i]) {
                cur.mat[i] = best_m;
                cur_sc = best_m_sc;
                improved++;
            }
        }

        // Priority pass over active orbits!
        int prio_levels[6] = {5, 25, 60, 120, 250, 500};
        for (size_t i = 0; i < orbits.size(); ++i) {
            if (cur.mat[i] == 0) continue;
            double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (el > 24.0) break;

            double p_sc[6]; std::fill(p_sc, p_sc + 6, -1.0);
            std::vector<std::thread> ths;
            for (int pl = 0; pl < 6; ++pl) {
                ths.emplace_back([&, pl]() {
                    Genome cand = cur; cand.prio[i] = prio_levels[pl];
                    std::vector<BlockSpec> cbl; CompiledFort ccf;
                    decode_genome(cand, orbits, cbl);
                    if (!compile_and_validate(cbl, ccf)) return;
                    long long tot = 0;
                    for (const auto& s : train_s) tot += sim_fast(ccf, s);
                    p_sc[pl] = (double)tot / train_s.size();
                });
            }
            for (auto& th : ths) th.join();
            for (int pl = 0; pl < 6; ++pl) {
                if (p_sc[pl] > cur_sc + 1e-9) {
                    cur_sc = p_sc[pl];
                    cur.prio[i] = prio_levels[pl];
                    improved++;
                }
            }
        }
        std::cout << "Pass " << pass << ": improved=" << improved << " Train(600)=" << cur_sc << "\n";
        if (improved == 0) break;
    }

    decode_genome(cur, orbits, bl);
    compile_and_validate(bl, cf);
    double final_val = eval_parallel(cf, val_s);
    std::cout << "Polished: Blocks=" << cf.n << " Cost=" << cf.init_cost << " Rep=" << (1000 - cf.init_cost)
              << " Train(600)=" << cur_sc << " Val(2000)=" << final_val << "\n";
    write_json("cand_polished.json", bl);
    return 0;
}
