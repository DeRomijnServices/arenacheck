#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

// Reuse core simulator logic, fast and clean.
struct BlockSpec {
    int x, y, z;
    int type; // 0 = wood, 1 = stone, 2 = iron
};

static const int COST[3] = {1, 3, 14};
static const int MAX_HP[3] = {30, 80, 240};

inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}
inline bool in_grid(int x, int y, int z) {
    return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10;
}
inline int idx(int x, int y, int z) {
    return (z * 24 + y) * 24 + x;
}

struct FortState {
    int8_t type[5760];
    int16_t hp[5760];
    int max_z;

    void clear() {
        memset(type, -1, sizeof(type));
        memset(hp, 0, sizeof(hp));
        max_z = 0;
    }

    int check_support() {
        uint8_t steps[5760];
        int collapsed = 0;
        for (int z = 0; z <= max_z; ++z) {
            int base = z * 576;
            for (int loc = 0; loc < 576; ++loc) {
                int id = base + loc;
                if (type[id] < 0) {
                    steps[id] = 99;
                    continue;
                }
                if (z == 0) {
                    steps[id] = 0;
                } else if (z == 2) {
                    int x = loc % 24, y = loc / 24;
                    if ((x == 11 || x == 12) && (y == 11 || y == 12)) steps[id] = 0;
                    else steps[id] = steps[id - 576];
                } else {
                    steps[id] = steps[id - 576];
                }
            }
            if (z > 0) {
                for (int pass = 0; pass < 2; ++pass) {
                    uint8_t next_s[576];
                    memcpy(next_s, steps + base, 576);
                    for (int y = 0; y < 24; ++y) {
                        for (int x = 0; x < 24; ++x) {
                            int loc = y * 24 + x;
                            int id = base + loc;
                            if (type[id] < 0) continue;
                            uint8_t best = steps[id];
                            if (x > 0 && steps[id - 1] + 1 < best) best = steps[id - 1] + 1;
                            if (x < 23 && steps[id + 1] + 1 < best) best = steps[id + 1] + 1;
                            if (y > 0 && steps[id - 24] + 1 < best) best = steps[id - 24] + 1;
                            if (y < 23 && steps[id + 24] + 1 < best) best = steps[id + 24] + 1;
                            next_s[loc] = best;
                        }
                    }
                    memcpy(steps + base, next_s, 576);
                }
                for (int loc = 0; loc < 576; ++loc) {
                    int id = base + loc;
                    if (type[id] >= 0 && steps[id] > 2) {
                        type[id] = -1;
                        hp[id] = 0;
                        steps[id] = 99;
                        collapsed++;
                    }
                }
            }
        }
        return collapsed;
    }
};

struct Cell { int8_t x, y, z; };
struct Shot { int kind; int dmg; std::vector<Cell> cells; };
struct Wave { std::vector<Shot> shots; };
struct Siege { Wave waves[40]; };

static void random_edge_point(std::mt19937_64& rng, double& x0, double& y0) {
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> u_dist(0.5, 23.5);
    int e = edge_dist(rng);
    double u = u_dist(rng);
    if (e == 0) { x0 = 0.0; y0 = u; }
    else if (e == 1) { x0 = 24.0; y0 = u; }
    else if (e == 2) { x0 = u; y0 = 0.0; }
    else { x0 = u; y0 = 24.0; }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double z_mid, std::vector<Cell>& out) {
    double a = 3.0 - 4.0 * z_mid;
    double b = 4.0 * z_mid - 2.5;
    double c = 0.5;
    double disc = b * b - 4.0 * a * c;
    double t_max = (-b - std::sqrt(disc)) / (2.0 * a);
    double dx = xt - x0, dy = yt - y0;
    std::vector<double> ts;
    ts.reserve(80);
    ts.push_back(0.0); ts.push_back(t_max);
    if (std::abs(dx) > 1e-9) for (int xi = 0; xi <= 24; ++xi) { double t = (xi - x0) / dx; if (t > 0.0 && t < t_max) ts.push_back(t); }
    if (std::abs(dy) > 1e-9) for (int yi = 0; yi <= 24; ++yi) { double t = (yi - y0) / dy; if (t > 0.0 && t < t_max) ts.push_back(t); }
    for (int zi = 0; zi <= 10; ++zi) {
        double d = b * b - 4.0 * a * (c - zi);
        if (d > 0.0) {
            double sd = std::sqrt(d);
            double t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
            if (t1 > 0.0 && t1 < t_max) ts.push_back(t1);
            if (t2 > 0.0 && t2 < t_max) ts.push_back(t2);
        }
    }
    std::sort(ts.begin(), ts.end());
    out.clear();
    int px = -1, py = -1, pz = -1;
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx);
        int iy = (int)std::floor(y0 + tm * dy);
        int iz = (int)std::floor((a * tm + b) * tm + c);
        if (in_grid(ix, iy, iz) && (ix != px || iy != py || iz != pz)) {
            out.push_back({(int8_t)ix, (int8_t)iy, (int8_t)iz});
            px = ix; py = iy; pz = iz;
        }
    }
}

static void trace_ram(double x0, double y0, double xt, double yt, std::vector<Cell>& out) {
    double dx = xt - x0, dy = yt - y0;
    std::vector<double> ts;
    ts.reserve(60);
    ts.push_back(0.0); ts.push_back(1.0);
    if (std::abs(dx) > 1e-9) for (int xi = 0; xi <= 24; ++xi) { double t = (xi - x0) / dx; if (t > 0.0 && t < 1.0) ts.push_back(t); }
    if (std::abs(dy) > 1e-9) for (int yi = 0; yi <= 24; ++yi) { double t = (yi - y0) / dy; if (t > 0.0 && t < 1.0) ts.push_back(t); }
    std::sort(ts.begin(), ts.end());
    out.clear();
    int px = -1, py = -1;
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx), iy = (int)std::floor(y0 + tm * dy);
        if (in_grid(ix, iy, 0) && (ix != px || iy != py)) {
            out.push_back({(int8_t)ix, (int8_t)iy, 0});
            px = ix; py = iy;
        }
    }
}

static void generate_sieges(int num_sieges, uint64_t seed, std::vector<Siege>& sieges) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> zmid_dist(3.0, 9.0);
    std::normal_distribution<double> b_err(0.0, 1.6);
    std::normal_distribution<double> f_err(0.0, 2.4);
    std::uniform_real_distribution<double> ram_t(11.1, 12.9);
    sieges.resize(num_sieges);
    for (int s = 0; s < num_sieges; ++s) {
        for (int w = 1; w <= 40; ++w) {
            auto& shots = sieges[s].waves[w - 1].shots;
            int nb = 4 + w, nf = (w % 2 == 0) ? w : 0;
            std::vector<int> order(nb + nf, 0);
            for (int i = nb; i < nb + nf; ++i) order[i] = 1;
            std::shuffle(order.begin(), order.end(), rng);
            for (int kind : order) {
                Shot sh; sh.kind = kind; sh.dmg = (kind == 0) ? (60 + 6 * w) : 0;
                double x0, y0; random_edge_point(rng, x0, y0);
                double xt = 12.0 + (kind == 0 ? b_err(rng) : f_err(rng));
                double yt = 12.0 + (kind == 0 ? b_err(rng) : f_err(rng));
                trace_parabola(x0, y0, xt, yt, zmid_dist(rng), sh.cells);
                shots.push_back(std::move(sh));
            }
            if (w % 3 == 0) {
                for (int r = 0; r < 2; ++r) {
                    Shot sh; sh.kind = 2; sh.dmg = 200 + 20 * w;
                    double x0, y0; random_edge_point(rng, x0, y0);
                    trace_ram(x0, y0, ram_t(rng), ram_t(rng), sh.cells);
                    shots.push_back(std::move(sh));
                }
            }
        }
    }
}

struct EvalRes {
    double score;
    int cost;
    double left_coins;
    double ram_pct;
    double bld_pct;
    double coll;
    double burn;
};

static EvalRes eval_fort(const std::vector<BlockSpec>& blocks, const std::vector<Siege>& sieges) {
    FortState init;
    init.clear();
    int total_cost = 0;
    for (const auto& b : blocks) {
        if (!in_grid(b.x, b.y, b.z) || is_core(b.x, b.y, b.z)) return {-1, 9999, 0, 0, 0, 0, 0};
        int id = idx(b.x, b.y, b.z);
        if (init.type[id] >= 0) return {-1, 9999, 0, 0, 0, 0, 0};
        init.type[id] = b.type;
        init.hp[id] = MAX_HP[b.type];
        if (b.z > init.max_z) init.max_z = b.z;
        total_cost += COST[b.type];
    }
    if (total_cost > 1000) return {-1, total_cost, 0, 0, 0, 0, 0};
    FortState sup = init;
    if (sup.check_support() > 0) return {-1, total_cost, 0, 0, 0, 0, 0};

    int init_coins = 1000 - total_cost;
    int n_sieges = (int)sieges.size();
    double sum_s = 0, sum_c = 0, sum_coll = 0, sum_burn = 0;
    int kr = 0, kb = 0;
    static const int DX[6] = {0, 1, -1, 0, 0, 0};
    static const int DY[6] = {0, 0, 0, 1, -1, 0};
    static const int DZ[6] = {1, 0, 0, 0, 0, -1};

    for (int s = 0; s < n_sieges; ++s) {
        FortState st = init;
        int coins = init_coins;
        int core_hp = 100;
        int survived = 0;
        int killer = -1;
        for (int w = 0; w < 40; ++w) {
            for (const auto& sh : sieges[s].waves[w].shots) {
                if (core_hp <= 0) break;
                if (sh.kind == 1) {
                    for (const auto& c : sh.cells) {
                        if (is_core(c.x, c.y, c.z)) break;
                        int id = idx(c.x, c.y, c.z);
                        if (st.type[id] >= 0) {
                            if (st.type[id] == 0) {
                                int q[8], qh = 0, qt = 0;
                                st.type[id] = -1; st.hp[id] = 0; q[qt++] = id;
                                while (qh < qt && qt < 8) {
                                    int cur = q[qh++];
                                    int cz = cur / 576, rem = cur % 576, cy = rem / 24, cx = rem % 24;
                                    for (int d = 0; d < 6 && qt < 8; ++d) {
                                        int nx = cx + DX[d], ny = cy + DY[d], nz = cz + DZ[d];
                                        if (in_grid(nx, ny, nz)) {
                                            int nid = idx(nx, ny, nz);
                                            if (st.type[nid] == 0) {
                                                st.type[nid] = -1; st.hp[nid] = 0; q[qt++] = nid;
                                            }
                                        }
                                    }
                                }
                                sum_burn += qt;
                                sum_coll += st.check_support();
                            }
                            break;
                        }
                    }
                } else {
                    int dmg = sh.dmg;
                    for (const auto& c : sh.cells) {
                        if (is_core(c.x, c.y, c.z)) {
                            core_hp -= dmg;
                            if (core_hp <= 0) killer = sh.kind;
                            break;
                        }
                        int id = idx(c.x, c.y, c.z);
                        if (st.type[id] >= 0) {
                            if (st.hp[id] > dmg) { st.hp[id] -= dmg; dmg = 0; break; }
                            else {
                                dmg -= st.hp[id]; st.type[id] = -1; st.hp[id] = 0;
                                sum_coll += st.check_support();
                                if (dmg == 0) break;
                            }
                        }
                    }
                }
            }
            if (core_hp <= 0) break;
            survived = w + 1;
            if (coins > 0) {
                for (const auto& b : blocks) {
                    int id = idx(b.x, b.y, b.z);
                    if (st.type[id] < 0) {
                        int cost = COST[b.type];
                        if (coins >= cost) {
                            bool ok = (b.z == 0) ||
                                (b.z == 2 && (b.x == 11 || b.x == 12) && (b.y == 11 || b.y == 12)) ||
                                (st.type[id - 576] >= 0);
                            if (ok) { st.type[id] = b.type; st.hp[id] = MAX_HP[b.type]; coins -= cost; }
                        }
                    }
                }
            }
        }
        sum_s += survived;
        sum_c += coins;
        if (killer == 2) kr++; else if (killer == 0) kb++;
    }
    return {sum_s / n_sieges, total_cost, sum_c / n_sieges, 100.0 * kr / n_sieges, 100.0 * kb / n_sieges, sum_coll / n_sieges, sum_burn / n_sieges};
}

// Build symmetric fort from a 3D grid of orbits: (x in 12..23, y in 12..x, z in 0..9)
static std::vector<BlockSpec> build_from_grid(const int8_t grid[10][24][24]) {
    struct Item { int z; double dist; int x, y, t; };
    std::vector<Item> items;
    for (int z = 0; z < 10; ++z) {
        for (int y = 0; y < 24; ++y) {
            for (int x = 0; x < 24; ++x) {
                if (grid[z][y][x] >= 0 && !is_core(x, y, z)) {
                    double dx = (x + 0.5) - 12.0;
                    double dy = (y + 0.5) - 12.0;
                    items.push_back({z, dx*dx + dy*dy, x, y, grid[z][y][x]});
                }
            }
        }
    }
    // Order: bottom-to-top, inner-to-outer
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        if (a.z != b.z) return a.z < b.z;
        if (std::abs(a.dist - b.dist) > 1e-6) return a.dist < b.dist;
        if (a.y != b.y) return a.y < b.y;
        return a.x < b.x;
    });
    std::vector<BlockSpec> res;
    res.reserve(items.size());
    for (const auto& it : items) res.push_back({it.x, it.y, it.z, it.t});
    return res;
}

static void set_sym(int8_t grid[10][24][24], int x, int y, int z, int8_t t) {
    // x >= 12, y >= 12
    int xs[2] = {x, 23 - x};
    int ys[2] = {y, 23 - y};
    for (int a = 0; a < 2; ++a) {
        for (int b = 0; b < 2; ++b) {
            grid[z][ys[b]][xs[a]] = t;
            grid[z][xs[a]][ys[b]] = t;
        }
    }
}

int main() {
    std::vector<Siege> sieges;
    generate_sieges(150, 12345, sieges);

    // Test 1: Pure stone dome with various z=0 ram radii (L2) and roof heights
    printf("=== Parametric Exploration ===\n");
    auto test_cfg = [&](const char* name, double r0, double r1, double r2, double r3, double r4, int iron_z0_r, int iron_z1_r, int iron_z2_r) {
        int8_t g[10][24][24];
        memset(g, -1, sizeof(g));
        double rs[5] = {r0, r1, r2, r3, r4};
        for (int z = 0; z < 5; ++z) {
            for (int x = 12; x < 24; ++x) {
                for (int y = 12; y <= x; ++y) {
                    if (is_core(x, y, z)) continue;
                    double d = std::hypot(x - 11.5, y - 11.5);
                    if (d <= rs[z]) {
                        int t = 1; // stone
                        if (z == 0 && d <= iron_z0_r + 0.01) t = 2;
                        if (z == 1 && d <= iron_z1_r + 0.01) t = 2;
                        if (z == 2 && d <= iron_z2_r + 0.01) t = 2;
                        set_sym(g, x, y, z, t);
                    }
                }
            }
        }
        auto blocks = build_from_grid(g);
        auto res = eval_fort(blocks, sieges);
        printf("%-32s | cost=%3d | score=%6.2f | left=%5.1f | ram=%4.1f%% bld=%4.1f%%\n",
               name, res.cost, res.score, res.left_coins, res.ram_pct, res.bld_pct);
    };

    test_cfg("stone r0=4.5 r1=2.5 r2=2.0 r3=1.5", 4.5, 2.5, 2.0, 1.5, 0.0, 0, 0, 0);
    test_cfg("stone r0=5.5 r1=2.5 r2=2.0 r3=1.5", 5.5, 2.5, 2.0, 1.5, 0.0, 0, 0, 0);
    test_cfg("stone r0=6.5 r1=2.5 r2=2.0 r3=1.5", 6.5, 2.5, 2.0, 1.5, 0.0, 0, 0, 0);
    test_cfg("iron-core z0<=1.8 + stone r0=4.5",  4.5, 2.5, 2.0, 1.5, 0.0, 2, 0, 0);
    test_cfg("iron-core z0<=2.6 + stone r0=4.5",  4.5, 2.5, 2.0, 1.5, 0.0, 3, 0, 0);
    test_cfg("iron-core z0<=1.8 z1<=1.8 z2<=1.0", 4.5, 2.5, 2.0, 1.5, 0.0, 2, 2, 1);
    test_cfg("iron-core z0<=2.6 z1<=1.8 z2<=1.6", 4.5, 2.5, 2.0, 1.5, 0.0, 3, 2, 2);
    test_cfg("compact iron z0=2.6 z1=2.0 z2=1.6", 2.6, 2.0, 1.6, 1.0, 0.0, 3, 2, 2);
    test_cfg("compact iron+stone z0=3.6",         3.6, 2.0, 1.6, 1.0, 0.0, 2, 2, 1);
    test_cfg("tall stone roof r0=5.5 z2..4",      5.5, 2.5, 2.0, 1.6, 1.0, 2, 0, 0);
    test_cfg("super tight iron z0=2.0 z1=1.6",    2.0, 1.6, 1.0, 0.0, 0.0, 2, 2, 1);
    test_cfg("super tight iron+stone z0=3.6",     3.6, 1.6, 1.6, 1.0, 0.0, 2, 0, 0);

    return 0;
}
