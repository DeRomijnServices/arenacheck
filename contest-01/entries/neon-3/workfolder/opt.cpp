#include <algorithm>
#include <chrono>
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

struct BlockSpec {
    int x, y, z;
    int type; // 0 = wood, 1 = stone, 2 = iron
};

static const int COST[3] = {1, 3, 14};
static const int MAX_HP[3] = {30, 80, 240};
static const char* TYPE_NAME[3] = {"wood", "stone", "iron"};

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

struct Orbit {
    int x, y, z; // canonical: 12 <= y <= x <= 19
    std::vector<std::pair<int, int>> xy_cells;
};

static std::vector<Orbit> build_orbits(int max_r = 7, int max_z = 9) {
    std::vector<Orbit> orbits;
    for (int z = 0; z <= max_z; ++z) {
        for (int x = 12; x <= 12 + max_r; ++x) {
            for (int y = 12; y <= x; ++y) {
                if (is_core(x, y, z)) continue;
                // Keep within reasonable radius for higher z
                double d = std::hypot(x - 11.5, y - 11.5);
                if (z >= 2 && d > 5.5) continue;
                if (z >= 4 && d > 4.0) continue;
                if (z >= 6 && d > 2.5) continue;
                Orbit o;
                o.x = x; o.y = y; o.z = z;
                bool seen[24][24] = {};
                int xs[2] = {x, 23 - x};
                int ys[2] = {y, 23 - y};
                for (int a = 0; a < 2; ++a) {
                    for (int b = 0; b < 2; ++b) {
                        int cx = xs[a], cy = ys[b];
                        if (!seen[cy][cx]) { seen[cy][cx] = true; o.xy_cells.push_back({cx, cy}); }
                        if (!seen[cx][cy]) { seen[cx][cy] = true; o.xy_cells.push_back({cy, cx}); }
                    }
                }
                orbits.push_back(std::move(o));
            }
        }
    }
    return orbits;
}

struct Design {
    std::vector<int8_t> mat; // -1, 0, 1, 2 per orbit
    std::vector<double> prio; // repair priority (lower = earlier), respecting z-1 before z
};

static std::vector<BlockSpec> design_to_blocks(const Design& d, const std::vector<Orbit>& orbits) {
    // Compute effective priority enforcing that (x, y, z) has prio >= (x, y, z-1) + eps
    int n = (int)orbits.size();
    // Map (x, y, z) -> orbit index
    static int oidx[10][24][24];
    memset(oidx, -1, sizeof(oidx));
    for (int i = 0; i < n; ++i) oidx[orbits[i].z][orbits[i].y][orbits[i].x] = i;

    std::vector<double> eff(n);
    for (int i = 0; i < n; ++i) {
        eff[i] = d.prio[i];
        int z = orbits[i].z;
        if (z > 0 && !(z == 2 && orbits[i].x == 12 && orbits[i].y == 12)) {
            int below = oidx[z - 1][orbits[i].y][orbits[i].x];
            if (below >= 0 && d.mat[below] >= 0) {
                if (eff[i] <= eff[below] + 1e-4) eff[i] = eff[below] + 1e-4;
            }
        }
    }
    std::vector<int> order;
    order.reserve(n);
    for (int i = 0; i < n; ++i) if (d.mat[i] >= 0) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (std::abs(eff[a] - eff[b]) > 1e-9) return eff[a] < eff[b];
        if (orbits[a].z != orbits[b].z) return orbits[a].z < orbits[b].z;
        return a < b;
    });

    std::vector<BlockSpec> blocks;
    for (int oi : order) {
        int8_t t = d.mat[oi];
        int z = orbits[oi].z;
        for (auto [cx, cy] : orbits[oi].xy_cells) {
            blocks.push_back({cx, cy, z, t});
        }
    }
    return blocks;
}

struct EvalRes {
    double score;
    double se;
    int cost;
    double left_coins;
    double ram_pct;
    double bld_pct;
    double coll;
    double burn;
};

static EvalRes eval_fort(const std::vector<BlockSpec>& blocks, const std::vector<Siege>& sieges, int limit = -1) {
    FortState init;
    init.clear();
    int total_cost = 0;
    for (const auto& b : blocks) {
        int id = idx(b.x, b.y, b.z);
        init.type[id] = b.type;
        init.hp[id] = MAX_HP[b.type];
        if (b.z > init.max_z) init.max_z = b.z;
        total_cost += COST[b.type];
    }
    if (total_cost > 1000) return {-1, 0, total_cost, 0, 0, 0, 0, 0};
    FortState sup = init;
    if (sup.check_support() > 0) return {-1, 0, total_cost, 0, 0, 0, 0, 0};

    int init_coins = 1000 - total_cost;
    int n_sieges = (limit > 0 && limit < (int)sieges.size()) ? limit : (int)sieges.size();
    double sum_s = 0, sum_s2 = 0, sum_c = 0, sum_coll = 0, sum_burn = 0;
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
        sum_s2 += survived * survived;
        sum_c += coins;
        if (killer == 2) kr++; else if (killer == 0) kb++;
    }
    double avg = sum_s / n_sieges;
    double var = std::max(0.0, sum_s2 / n_sieges - avg * avg);
    double se = std::sqrt(var / std::max(1, n_sieges - 1));
    return {avg, se, total_cost, sum_c / n_sieges, 100.0 * kr / n_sieges, 100.0 * kb / n_sieges, sum_coll / n_sieges, sum_burn / n_sieges};
}

static void save_json(const std::string& path, const std::vector<BlockSpec>& blocks) {
    std::ofstream out(path);
    out << "{\"blocks\":[\n";
    for (size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i];
        out << "{\"x\":" << b.x << ",\"y\":" << b.y << ",\"z\":" << b.z << ",\"type\":\"" << TYPE_NAME[b.type] << "\"}";
        if (i + 1 < blocks.size()) out << ",\n";
        else out << "\n";
    }
    out << "]}\n";
}

static void print_fort_slices(const std::vector<BlockSpec>& blocks) {
    char g[10][24][24];
    memset(g, '.', sizeof(g));
    int maxz = 0;
    for (const auto& b : blocks) {
        g[b.z][b.y][b.x] = (b.type == 0 ? 'W' : (b.type == 1 ? 'S' : 'I'));
        if (b.z > maxz) maxz = b.z;
    }
    for (int z = 0; z <= 1; ++z)
        for (int y = 11; y <= 12; ++y)
            for (int x = 11; x <= 12; ++x)
                g[z][y][x] = 'C';
    for (int z = 0; z <= maxz; ++z) {
        printf("--- z=%d ---\n", z);
        for (int y = 6; y <= 17; ++y) {
            for (int x = 6; x <= 17; ++x) putchar(g[z][y][x]);
            putchar('\n');
        }
    }
}

int main(int argc, char** argv) {
    int seconds = (argc > 1) ? std::atoi(argv[1]) : 45;
    uint64_t seed = (argc > 2) ? std::strtoull(argv[2], nullptr, 10) : 777;
    std::string out_path = (argc > 3) ? argv[3] : "best_fort.json";

    std::vector<Siege> train_sieges, val_sieges;
    generate_sieges(120, 100001 + seed, train_sieges);
    generate_sieges(400, 999999, val_sieges);

    auto orbits = build_orbits(7, 9);
    int n_orb = (int)orbits.size();
    printf("Orbits: %d | Running SA+HC for %ds...\n", n_orb, seconds);

    std::mt19937_64 rng(seed);

    // Initialize with a decent starting fort
    Design cur;
    cur.mat.assign(n_orb, -1);
    cur.prio.resize(n_orb);
    for (int i = 0; i < n_orb; ++i) {
        double d = std::hypot(orbits[i].x - 11.5, orbits[i].y - 11.5);
        int z = orbits[i].z;
        cur.prio[i] = d * 2.0 + z * 0.5;
        if (z == 2 && orbits[i].x == 12 && orbits[i].y == 12) cur.prio[i] = 0.1;
        if (z == 0 && d <= 2.6) cur.mat[i] = 2;
        else if (z == 0 && d <= 4.5) cur.mat[i] = 1;
        else if (z == 1 && d <= 1.8) cur.mat[i] = 2;
        else if (z == 1 && d <= 2.6) cur.mat[i] = 1;
        else if (z == 2 && d <= 1.6) cur.mat[i] = 2;
        else if (z == 2 && d <= 2.2) cur.mat[i] = 1;
        else if (z == 3 && d <= 1.6) cur.mat[i] = 1;
    }

    auto cur_blocks = design_to_blocks(cur, orbits);
    auto cur_eval = eval_fort(cur_blocks, train_sieges);
    Design best = cur;
    double best_train = cur_eval.score;
    auto best_val = eval_fort(cur_blocks, val_sieges);
    save_json(out_path, cur_blocks);
    printf("Init | cost=%3d | train=%.3f | val=%.3f +/- %.3f | left=%.1f ram=%.1f%% bld=%.1f%%\n",
           best_val.cost, best_train, best_val.score, best_val.se, best_val.left_coins, best_val.ram_pct, best_val.bld_pct);

    auto t0 = std::chrono::steady_clock::now();
    int iters = 0;
    int accepted = 0;
    std::uniform_real_distribution<double> u01(0.0, 1.0);

    while (true) {
        double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (elapsed >= seconds) break;
        double frac = elapsed / seconds;
        double temp = 0.25 * std::pow(0.01, frac); // 0.25 -> 0.0025

        Design cand = cur;
        int move = rng() % 100;
        if (move < 65) {
            // Change 1 orbit material
            int oi = rng() % n_orb;
            int8_t old_m = cand.mat[oi];
            int8_t new_m = (int8_t)(rng() % 4) - 1;
            if (new_m == old_m) new_m = ((old_m + 2) % 4) - 1;
            cand.mat[oi] = new_m;
        } else if (move < 85) {
            // Change 2 orbits simultaneously (helps trade budget across orbits!)
            int o1 = rng() % n_orb, o2 = rng() % n_orb;
            cand.mat[o1] = (int8_t)(rng() % 4) - 1;
            cand.mat[o2] = (int8_t)(rng() % 4) - 1;
        } else {
            // Perturb repair priority of 1 or 2 active orbits
            std::vector<int> active;
            for (int i = 0; i < n_orb; ++i) if (cand.mat[i] >= 0) active.push_back(i);
            if (!active.empty()) {
                int oi = active[rng() % active.size()];
                cand.prio[oi] = u01(rng) * 20.0;
            }
        }

        auto blocks = design_to_blocks(cand, orbits);
        // Quick cost check before eval
        int cost = 0;
        for (const auto& b : blocks) cost += COST[b.type];
        if (cost > 1000) continue;

        auto ev = eval_fort(blocks, train_sieges);
        if (ev.score < 0) continue; // invalid support
        iters++;

        double delta = ev.score - cur_eval.score;
        if (delta >= 0 || u01(rng) < std::exp(delta / temp)) {
            cur = std::move(cand);
            cur_eval = ev;
            accepted++;
            if (ev.score > best_train + 1e-6) {
                best_train = ev.score;
                auto val = eval_fort(blocks, val_sieges);
                if (val.score > best_val.score) {
                    best = cur;
                    best_val = val;
                    save_json(out_path, blocks);
                    printf("[%5.1fs it=%4d] NEW BEST | cost=%3d | train=%.3f | val=%.3f +/- %.3f | left=%.1f ram=%.1f%% bld=%.1f%% coll=%.1f burn=%.1f\n",
                           elapsed, iters, val.cost, best_train, val.score, val.se, val.left_coins, val.ram_pct, val.bld_pct, val.coll, val.burn);
                    fflush(stdout);
                }
            }
        }
    }

    printf("\nDone! %d valid evals, %d accepted.\n", iters, accepted);
    auto best_blocks = design_to_blocks(best, orbits);
    printf("Final Val: %.3f +/- %.3f | cost=%d | left=%.1f | ram=%.1f%% bld=%.1f%% coll=%.1f burn=%.1f\n",
           best_val.score, best_val.se, best_val.cost, best_val.left_coins, best_val.ram_pct, best_val.bld_pct, best_val.coll, best_val.burn);
    print_fort_slices(best_blocks);
    return 0;
}
