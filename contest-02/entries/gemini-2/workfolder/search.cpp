#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

enum BlockType : uint8_t { EMPTY = 0, WOOD = 1, STONE = 2, IRON = 3 };

static inline int block_cost(uint8_t t) {
    return (t == WOOD) ? 1 : (t == STONE) ? 3 : (t == IRON) ? 14 : 0;
}
static inline int block_max_hp(uint8_t t) {
    return (t == WOOD) ? 30 : (t == STONE) ? 80 : (t == IRON) ? 240 : 0;
}
static inline const char* block_name(uint8_t t) {
    return (t == WOOD) ? "wood" : (t == STONE) ? "stone" : "iron";
}

struct BlockSpec {
    int x, y, z;
    uint8_t type;
};

static inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}
static inline bool is_on_core_top(int x, int y, int z) {
    return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12);
}

struct Cell { int8_t x, y, z; };

// Pre-generated siege scenarios for ultra-fast Common Random Numbers (CRN) evaluation!
// Wait: pre-tracing every parabola and ram in 1000 sieges ONCE upfront means evaluating a fort
// does ZERO trig/sqrt/sorting/RNG during search!! It just walks pre-computed Cell arrays!!
// HOLD ON! Let's check memory for 1000 pre-traced sieges:
// Per siege, waves 1..40:
// Total boulders in waves 1..40 = sum_{n=1}^{40} (4+n) = 40*4 + 820 = 980 boulders.
// Total firepots in waves 1..40 = 2+4+...+40 = 420 firepots.
// Total rams in waves 1..40 = 13 * 2 = 26 rams.
// Total shots per siege = 1426 shots * ~35 cells * 3 bytes = ~150 KB per siege!
// For 1000 sieges = 150 MB!!
// Evaluating 1 siege on pre-traced paths will take MICROSECONDS (50x faster than tracing)!!

struct PreShot {
    uint8_t kind; // 0 = boulder, 1 = firepot, 2 = ram
    uint8_t ncells;
    int16_t dmg;
    uint32_t offset;
};

struct PreWave {
    uint32_t shot_start;
    uint16_t nshots; // boulders+firepots mixed, then rams at end
};

struct PreSiege {
    PreWave waves[40];
};

struct PreDataset {
    std::vector<Cell> cells;
    std::vector<PreShot> shots;
    std::vector<PreSiege> sieges;

    static void sample_edge(std::mt19937_64& rng, double& x0, double& y0) {
        std::uniform_int_distribution<int> edge_dist(0, 3);
        std::uniform_real_distribution<double> pos_dist(0.5, 23.5);
        int e = edge_dist(rng);
        double p = pos_dist(rng);
        if (e == 0) { x0 = 0.0; y0 = p; }
        else if (e == 1) { x0 = 24.0; y0 = p; }
        else if (e == 2) { x0 = p; y0 = 0.0; }
        else { x0 = p; y0 = 24.0; }
    }

    static int trace_parabola(double x0, double y0, double xt, double yt, double h_mid, Cell* out_cells) {
        double a = 3.0 - 4.0 * h_mid;
        double b = 4.0 * h_mid - 2.5;
        double c = 0.5;
        double disc = b * b - 4.0 * a * c;
        double u_end = (-b - std::sqrt(disc)) / (2.0 * a);
        double dx = xt - x0, dy = yt - y0;
        if (dx > 1e-12) { double ux = (24.0 - x0) / dx; if (ux >= 0.0 && ux < u_end) u_end = ux; }
        else if (dx < -1e-12) { double ux = (0.0 - x0) / dx; if (ux >= 0.0 && ux < u_end) u_end = ux; }
        if (dy > 1e-12) { double uy = (24.0 - y0) / dy; if (uy >= 0.0 && uy < u_end) u_end = uy; }
        else if (dy < -1e-12) { double uy = (0.0 - y0) / dy; if (uy >= 0.0 && uy < u_end) u_end = uy; }

        double us[96];
        int nu = 0;
        us[nu++] = 0.0; us[nu++] = u_end;
        if (std::abs(dx) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(x0, x0 + dx * u_end)));
            int kmax = std::min(23, (int)std::floor(std::max(x0, x0 + dx * u_end)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - x0) / dx;
                if (u > 1e-12 && u < u_end - 1e-12) us[nu++] = u;
            }
        }
        if (std::abs(dy) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(y0, y0 + dy * u_end)));
            int kmax = std::min(23, (int)std::floor(std::max(y0, y0 + dy * u_end)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - y0) / dy;
                if (u > 1e-12 && u < u_end - 1e-12) us[nu++] = u;
            }
        }
        for (int kz = 1; kz <= 10; ++kz) {
            double d = b * b - 4.0 * a * (c - kz);
            if (d > 0.0) {
                double sd = std::sqrt(d);
                double u1 = (-b + sd) / (2.0 * a), u2 = (-b - sd) / (2.0 * a);
                if (u1 > 1e-12 && u1 < u_end - 1e-12) us[nu++] = u1;
                if (u2 > 1e-12 && u2 < u_end - 1e-12) us[nu++] = u2;
            }
        }
        std::sort(us, us + nu);
        int ncells = 0;
        for (int i = 0; i + 1 < nu; ++i) {
            if (us[i + 1] - us[i] < 1e-11) continue;
            double um = 0.5 * (us[i] + us[i + 1]);
            int cx = (int)std::floor(x0 + dx * um);
            int cy = (int)std::floor(y0 + dy * um);
            int cz = (int)std::floor((a * um + b) * um + c);
            if (cx < 0 || cx >= 24 || cy < 0 || cy >= 24 || cz < 0 || cz >= 10) continue;
            if (ncells > 0 && out_cells[ncells-1].x == cx && out_cells[ncells-1].y == cy && out_cells[ncells-1].z == cz) continue;
            out_cells[ncells++] = {(int8_t)cx, (int8_t)cy, (int8_t)cz};
            if (is_core(cx, cy, cz)) break; // stops at core anyway!
        }
        return ncells;
    }

    static int trace_ram(double x0, double y0, double xt, double yt, Cell* out_cells) {
        double dx = xt - x0, dy = yt - y0;
        double us[64];
        int nu = 0;
        us[nu++] = 0.0; us[nu++] = 1.0;
        if (std::abs(dx) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(x0, xt)));
            int kmax = std::min(23, (int)std::floor(std::max(x0, xt)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - x0) / dx;
                if (u > 1e-12 && u < 1.0 - 1e-12) us[nu++] = u;
            }
        }
        if (std::abs(dy) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(y0, yt)));
            int kmax = std::min(23, (int)std::floor(std::max(y0, yt)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - y0) / dy;
                if (u > 1e-12 && u < 1.0 - 1e-12) us[nu++] = u;
            }
        }
        std::sort(us, us + nu);
        int ncells = 0;
        for (int i = 0; i + 1 < nu; ++i) {
            if (us[i + 1] - us[i] < 1e-11) continue;
            double um = 0.5 * (us[i] + us[i + 1]);
            int cx = (int)std::floor(x0 + dx * um);
            int cy = (int)std::floor(y0 + dy * um);
            if (cx < 0 || cx >= 24 || cy < 0 || cy >= 24) continue;
            if (ncells > 0 && out_cells[ncells-1].x == cx && out_cells[ncells-1].y == cy) continue;
            out_cells[ncells++] = {(int8_t)cx, (int8_t)cy, 0};
            if (is_core(cx, cy, 0)) break;
        }
        return ncells;
    }

    void generate(int num_sieges, uint64_t seed) {
        std::mt19937_64 rng(seed);
        std::uniform_real_distribution<double> hmid_dist(3.0, 9.0);
        std::normal_distribution<double> b_err(0.0, 1.6);
        std::normal_distribution<double> f_err(0.0, 2.4);
        std::uniform_real_distribution<double> ram_t(11.1, 12.9);

        sieges.resize(num_sieges);
        shots.reserve((size_t)num_sieges * 1426);
        cells.reserve((size_t)num_sieges * 35000);

        Cell buf[96];
        std::vector<int> kinds;

        for (int s = 0; s < num_sieges; ++s) {
            for (int w = 1; w <= 40; ++w) {
                uint32_t w_start = (uint32_t)shots.size();
                int nb = 4 + w;
                int nf = (w % 2 == 0) ? w : 0;
                kinds.clear();
                kinds.insert(kinds.end(), nb, 0);
                kinds.insert(kinds.end(), nf, 1);
                std::shuffle(kinds.begin(), kinds.end(), rng);

                for (int k : kinds) {
                    double x0, y0; sample_edge(rng, x0, y0);
                    double h_mid = hmid_dist(rng);
                    double xt = 12.0 + ((k == 0) ? b_err(rng) : f_err(rng));
                    double yt = 12.0 + ((k == 0) ? b_err(rng) : f_err(rng));
                    int nc = trace_parabola(x0, y0, xt, yt, h_mid, buf);
                    uint32_t off = (uint32_t)cells.size();
                    cells.insert(cells.end(), buf, buf + nc);
                    shots.push_back({(uint8_t)k, (uint8_t)nc, (int16_t)(k == 0 ? 60 + 6 * w : 0), off});
                }
                if (w % 3 == 0) {
                    for (int r = 0; r < 2; ++r) {
                        double x0, y0; sample_edge(rng, x0, y0);
                        double xt = ram_t(rng), yt = ram_t(rng);
                        int nc = trace_ram(x0, y0, xt, yt, buf);
                        uint32_t off = (uint32_t)cells.size();
                        cells.insert(cells.end(), buf, buf + nc);
                        shots.push_back({2, (uint8_t)nc, (int16_t)(200 + 20 * w), off});
                    }
                }
                sieges[s].waves[w - 1] = {w_start, (uint16_t)(shots.size() - w_start)};
            }
        }
    }
};

struct FastSim {
    uint8_t type[24][24][10];
    int16_t hp[24][24][10];
    int max_z;

    int enforce_support() {
        int removed = 0;
        uint8_t prev_dist[24][24];
        uint8_t cur_dist[24][24];
        memset(prev_dist, 99, sizeof(prev_dist));
        static const int dx[4] = {1, -1, 0, 0};
        static const int dy[4] = {0, 0, 1, -1};

        for (int z = 0; z <= max_z; ++z) {
            bool any_0 = false, any_1 = false, any_blk = false;
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (type[x][y][z] == EMPTY) {
                        cur_dist[x][y] = 99;
                    } else {
                        any_blk = true;
                        uint8_t d = (z == 0 || is_on_core_top(x, y, z)) ? 0 : prev_dist[x][y];
                        cur_dist[x][y] = d;
                        if (d == 0) any_0 = true;
                        else if (d == 1) any_1 = true;
                    }
                }
            }
            if (!any_blk) {
                memset(prev_dist, 99, sizeof(prev_dist));
                continue;
            }
            if (any_0) {
                for (int x = 0; x < 24; ++x) {
                    for (int y = 0; y < 24; ++y) {
                        if (cur_dist[x][y] == 0) {
                            for (int d = 0; d < 4; ++d) {
                                int nx = x + dx[d], ny = y + dy[d];
                                if ((unsigned)nx < 24u && (unsigned)ny < 24u && type[nx][ny][z] != EMPTY && cur_dist[nx][ny] > 1) {
                                    cur_dist[nx][ny] = 1;
                                    any_1 = true;
                                }
                            }
                        }
                    }
                }
            }
            if (any_1) {
                for (int x = 0; x < 24; ++x) {
                    for (int y = 0; y < 24; ++y) {
                        if (cur_dist[x][y] == 1) {
                            for (int d = 0; d < 4; ++d) {
                                int nx = x + dx[d], ny = y + dy[d];
                                if ((unsigned)nx < 24u && (unsigned)ny < 24u && type[nx][ny][z] != EMPTY && cur_dist[nx][ny] > 2) {
                                    cur_dist[nx][ny] = 2;
                                }
                            }
                        }
                    }
                }
            }
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (type[x][y][z] != EMPTY && cur_dist[x][y] > 2) {
                        type[x][y][z] = EMPTY;
                        hp[x][y][z] = 0;
                        cur_dist[x][y] = 99;
                        removed++;
                    }
                }
            }
            memcpy(prev_dist, cur_dist, sizeof(cur_dist));
        }
        return removed;
    }

    void fire_spread(int sx, int sy, int sz) {
        static const int fdx[6] = {0, 1, -1, 0, 0, 0};
        static const int fdy[6] = {0, 0, 0, 1, -1, 0};
        static const int fdz[6] = {1, 0, 0, 0, 0, -1};
        Cell q[8];
        int head = 0, tail = 0;
        q[tail++] = {(int8_t)sx, (int8_t)sy, (int8_t)sz};
        type[sx][sy][sz] = EMPTY;
        hp[sx][sy][sz] = 0;
        while (head < tail) {
            Cell c = q[head++];
            if (tail == 8) break;
            for (int d = 0; d < 6; ++d) {
                int nx = c.x + fdx[d], ny = c.y + fdy[d], nz = c.z + fdz[d];
                if ((unsigned)nx < 24u && (unsigned)ny < 24u && (unsigned)nz < 10u && type[nx][ny][nz] == WOOD) {
                    type[nx][ny][nz] = EMPTY;
                    hp[nx][ny][nz] = 0;
                    q[tail++] = {(int8_t)nx, (int8_t)ny, (int8_t)nz};
                    if (tail == 8) break;
                }
            }
        }
        enforce_support();
    }

    bool is_valid(const std::vector<BlockSpec>& specs, int& cost) {
        memset(type, 0, sizeof(type));
        cost = 0;
        max_z = 0;
        for (const auto& b : specs) {
            if ((unsigned)b.x >= 24u || (unsigned)b.y >= 24u || (unsigned)b.z >= 10u) return false;
            if (is_core(b.x, b.y, b.z)) return false;
            if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) return false;
            if (type[b.x][b.y][b.z] != EMPTY) return false;
            type[b.x][b.y][b.z] = b.type;
            cost += block_cost(b.type);
            if (b.z > max_z) max_z = b.z;
        }
        if (cost > 1000) return false;
        return enforce_support() == 0;
    }

    int run_one(const std::vector<BlockSpec>& specs, int initial_cost, int hm_z, const PreDataset& ds, int siege_idx) {
        memset(type, 0, sizeof(type));
        max_z = hm_z;
        for (const auto& b : specs) {
            type[b.x][b.y][b.z] = b.type;
            hp[b.x][b.y][b.z] = block_max_hp(b.type);
        }
        int coins = 1000 - initial_cost;
        int core_hp = 100;
        const PreSiege& sg = ds.sieges[siege_idx];
        const Cell* all_cells = ds.cells.data();
        const PreShot* all_shots = ds.shots.data();

        for (int w = 0; w < 40; ++w) {
            const PreWave& pw = sg.waves[w];
            for (uint32_t si = 0; si < pw.nshots; ++si) {
                const PreShot& sh = all_shots[pw.shot_start + si];
                const Cell* path = all_cells + sh.offset;
                int nc = sh.ncells;
                if (sh.kind != 1) { // boulder or ram
                    int dmg = sh.dmg;
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y, cz = path[i].z;
                        if (is_core(cx, cy, cz)) {
                            core_hp -= dmg;
                            break;
                        }
                        if (type[cx][cy][cz] != EMPTY) {
                            if (hp[cx][cy][cz] > dmg) {
                                hp[cx][cy][cz] -= dmg;
                                break;
                            } else {
                                dmg -= hp[cx][cy][cz];
                                type[cx][cy][cz] = EMPTY;
                                hp[cx][cy][cz] = 0;
                                // Note: if all columns sit straight on ground/core with no overhangs, enforce_support only needed if overhangs exist!
                                enforce_support();
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) return w;
                } else { // firepot
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y, cz = path[i].z;
                        if (is_core(cx, cy, cz)) break;
                        if (type[cx][cy][cz] != EMPTY) {
                            if (type[cx][cy][cz] == WOOD) {
                                fire_spread(cx, cy, cz);
                            }
                            break;
                        }
                    }
                }
            }

            // Repair
            if (coins > 0) {
                for (const auto& b : specs) {
                    if (type[b.x][b.y][b.z] == EMPTY) {
                        int c = block_cost(b.type);
                        if (coins >= c) {
                            if (b.z == 0 || is_on_core_top(b.x, b.y, b.z) || type[b.x][b.y][b.z - 1] != EMPTY) {
                                coins -= c;
                                type[b.x][b.y][b.z] = b.type;
                                hp[b.x][b.y][b.z] = block_max_hp(b.type);
                                if (coins == 0) break;
                            }
                        }
                    }
                }
            }
        }
        return 40;
    }
};

double eval_parallel(const std::vector<BlockSpec>& specs, const PreDataset& ds, int n_sieges, int n_threads) {
    FastSim vsim;
    int cost = 0;
    if (!vsim.is_valid(specs, cost)) return -1.0;
    int mz = vsim.max_z;

    std::vector<long long> partial(n_threads, 0);
    std::vector<std::thread> threads;
    threads.reserve(n_threads);
    for (int t = 0; t < n_threads; ++t) {
        threads.emplace_back([&, t]() {
            FastSim lsim;
            long long s = 0;
            for (int i = t; i < n_sieges; i += n_threads) {
                s += lsim.run_one(specs, cost, mz, ds, i);
            }
            partial[t] = s;
        });
    }
    long long tot = 0;
    for (int t = 0; t < n_threads; ++t) {
        threads[t].join();
        tot += partial[t];
    }
    return (double)tot / n_sieges;
}

void save_fort_json(const std::string& fname, const std::vector<BlockSpec>& specs) {
    std::ofstream f(fname);
    f << "{\"blocks\": [";
    for (size_t i = 0; i < specs.size(); ++i) {
        if (i > 0) f << ",";
        f << "{\"x\":" << specs[i].x << ",\"y\":" << specs[i].y << ",\"z\":" << specs[i].z
          << ",\"type\":\"" << block_name(specs[i].type) << "\"}";
    }
    f << "]}\n";
}

// D4 symmetric representation!
// Orbits indexed by (ox, oy) with 12 <= ox <= 23 and 12 <= oy <= ox (78 orbits), and z in 0..9.
// Material codes in genotype:
// 0 = EMPTY
// 1 = WOOD
// 2 = STONE
// 3 = IRON
// 4 = CHK_3D: ((x + y + z) & 1) == 0 ? STONE : WOOD  (0 horizontal or vertical wood neighbors!)
// 5 = CHK_2D: ((x + y) & 1) == 0 ? STONE : WOOD
// 6 = CHK_W2S: ((x + y + z) % 3 == 0) ? STONE : WOOD

struct Genotype {
    uint8_t cell[12][12][10]; // [ox - 12][oy - 12][z], valid for oy <= ox
    int order_mode = 0;       // 0 = (col_prio_inner_first, z), 1 = (z, col_prio_inner_first)

    Genotype() { memset(cell, 0, sizeof(cell)); }

    std::vector<BlockSpec> decode() const {
        uint8_t g[24][24][10];
        memset(g, 0, sizeof(g));

        for (int dx = 0; dx < 12; ++dx) {
            for (int dy = 0; dy <= dx; ++dy) {
                int ox = 12 + dx, oy = 12 + dy;
                // Generate up to 8 symmetric points
                int pts[8][2] = {
                    {ox, oy}, {23 - ox, oy}, {ox, 23 - oy}, {23 - ox, 23 - oy},
                    {oy, ox}, {23 - oy, ox}, {oy, 23 - ox}, {23 - oy, 23 - ox}
                };
                for (int z = 0; z < 10; ++z) {
                    uint8_t code = cell[dx][dy][z];
                    if (code == 0) continue;
                    for (int p = 0; p < 8; ++p) {
                        int x = pts[p][0], y = pts[p][1];
                        if (is_core(x, y, z)) continue;
                        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) continue;
                        uint8_t bt = EMPTY;
                        if (code <= 3) bt = code;
                        else if (code == 4) bt = (((x + y + z) & 1) == 0) ? STONE : WOOD;
                        else if (code == 5) bt = (((x + y) & 1) == 0) ? STONE : WOOD;
                        else if (code == 6) bt = (((x + y + z) % 3) == 0) ? STONE : WOOD;
                        g[x][y][z] = bt;
                    }
                }
            }
        }

        // Compute column repair priority:
        // Columns with high z blocks (boulder shield & core tower) should be repaired FIRST (inner to outer),
        // and pure z=0 ram apron blocks repaired inner-to-outer AFTER boulder shield columns!
        struct ColItem {
            double prio;
            int x, y;
        };
        std::vector<BlockSpec> out;
        out.reserve(512);

        if (order_mode == 0) {
            std::vector<ColItem> cols;
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    int col_h = -1;
                    for (int z = 0; z < 10; ++z) if (g[x][y][z] != EMPTY) col_h = z;
                    if (col_h < 0) continue;
                    double dist_eucl = std::hypot(x - 11.5, y - 11.5);
                    // Core roof columns first, then tall wall columns inner-first, then z=0 ram rings inner-first
                    double p = dist_eucl - (col_h >= 2 ? 20.0 : 0.0) - ((x >= 11 && x <= 12 && y >= 11 && y <= 12) ? 50.0 : 0.0);
                    cols.push_back({p, x, y});
                }
            }
            std::sort(cols.begin(), cols.end(), [](const ColItem& a, const ColItem& b) {
                return a.prio < b.prio;
            });
            for (const auto& c : cols) {
                for (int z = 0; z < 10; ++z) {
                    if (g[c.x][c.y][z] != EMPTY) {
                        out.push_back({c.x, c.y, z, g[c.x][c.y][z]});
                    }
                }
            }
        } else {
            for (int z = 0; z < 10; ++z) {
                std::vector<ColItem> layer;
                for (int x = 0; x < 24; ++x) {
                    for (int y = 0; y < 24; ++y) {
                        if (g[x][y][z] != EMPTY) {
                            layer.push_back({std::hypot(x - 11.5, y - 11.5), x, y});
                        }
                    }
                }
                std::sort(layer.begin(), layer.end(), [](const ColItem& a, const ColItem& b) { return a.prio < b.prio; });
                for (const auto& c : layer) out.push_back({c.x, c.y, z, g[c.x][c.y][z]});
            }
        }
        return out;
    }
};

int main() {
    int n_threads = std::max(1, (int)std::thread::hardware_concurrency());
    std::printf("Threads: %d. Generating pre-traced datasets...\n", n_threads);
    auto t0 = std::chrono::steady_clock::now();

    PreDataset train_ds, val_ds;
    train_ds.generate(400, 10001ULL);
    val_ds.generate(1600, 99999ULL);

    auto t1 = std::chrono::steady_clock::now();
    std::printf("Datasets ready in %.2fs (train=400, val=1600).\n",
                std::chrono::duration<double>(t1 - t0).count());

    // Phase 1: Broad Parametric Architecture Sweep!
    struct Candidate {
        double score;
        int cost;
        std::string desc;
        Genotype gen;
    };
    std::vector<Candidate> top_cands;

    auto try_cand = [&](const Genotype& g, const std::string& desc) {
        auto specs = g.decode();
        FastSim fs;
        int cost = 0;
        if (!fs.is_valid(specs, cost)) return;
        double sc = eval_parallel(specs, train_ds, 400, n_threads);
        top_cands.push_back({sc, cost, desc, g});
    };

    // Parametric Family A: Double / Triple Octagonal Repairable Walls + Core Tower + Ram Apron!
    // Notice Euclidean / octagonal distance from (11.5, 11.5):
    // L1 distance |x-11.5| + |y-11.5| <= L_max cuts off useless corners!
    for (int core_top_mat : {2, 3, 4}) { // stone, iron, chk3d
        for (int wall_mat : {2, 4, 6}) { // stone, chk3d, chk_w2s
            for (int thickness : {1, 2, 3}) { // r=3; r=3..4; r=3..5
                for (int l1_cut : {8, 9, 11, 20}) { // octagonal corner cut! (8,8) has |8-11.5|*2 = 7.0; (7,7) has 9.0; (6,6) has 11.0
                    for (int wh : {5, 6, 7}) {
                        for (int stilt : {0, 1}) { // wood stilts at low z on outer layers!
                            for (int ram_r : {5, 7, 9}) {
                                for (int ram_mat : {2, 5}) { // stone or 2D-checker wood/stone
                                    Genotype g;
                                    // Core roof tower (dx=0, dy=0 -> 11..12, 11..12)
                                    g.cell[0][0][2] = core_top_mat;
                                    g.cell[0][0][3] = (wall_mat == 2 ? 2 : 4);
                                    g.cell[0][0][4] = 4;
                                    // Optional overhang at z=2..3 on (12,13)->dx=1,dy=0
                                    // Wait: keep 100% repairable first, test overhang separately!

                                    for (int dx = 0; dx < 10; ++dx) {
                                        for (int dy = 0; dy <= dx; ++dy) {
                                            int ox = 12 + dx, oy = 12 + dy;
                                            int r_cheb = dx; // dx=3 is x=15 (i.e. [8..15] ring!)
                                            double l1 = (ox - 11.5) + (oy - 11.5);
                                            if (r_cheb >= 3 && r_cheb < 3 + thickness && l1 <= l1_cut + (r_cheb - 3) * 1.5) {
                                                int col_wh = wh + (r_cheb - 3);
                                                if (col_wh > 8) col_wh = 8;
                                                // Lower height near corners!
                                                if (dy >= 3) col_wh = std::max(3, col_wh - 1);
                                                for (int z = 0; z <= col_wh; ++z) {
                                                    if (z == 0) g.cell[dx][dy][z] = (ram_mat == 2 ? 2 : 2);
                                                    else if (stilt && z <= (r_cheb - 2)) g.cell[dx][dy][z] = 1; // 1-coin wood stilt!
                                                    else g.cell[dx][dy][z] = wall_mat;
                                                }
                                            } else if (r_cheb >= 3 && r_cheb <= ram_r && l1 <= ram_r + 3.5) {
                                                g.cell[dx][dy][0] = ram_mat;
                                            }
                                        }
                                    }
                                    char buf[128];
                                    std::snprintf(buf, sizeof(buf), "OctWall ct=%d wm=%d th=%d cut=%d wh=%d st=%d rr=%d rm=%d",
                                                  core_top_mat, wall_mat, thickness, l1_cut, wh, stilt, ram_r, ram_mat);
                                    try_cand(g, buf);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Parametric Family B: Hybrid Inner Overhang Shroud (z=1..4 on dx=1..2) + Outer Repairable Wall + Ram Apron!
    for (int inner_mat : {2, 3, 4}) {
        for (int outer_mat : {4, 6, 2}) {
            for (int outer_th : {1, 2}) {
                for (int wh : {5, 6}) {
                    for (int ram_r : {5, 7}) {
                        Genotype g;
                        for (int z = 2; z <= 4; ++z) g.cell[0][0][z] = (z == 2 ? inner_mat : 2);
                        // Overhang shroud dx=1 (10..13), z=2..4 (supported from core top!)
                        for (int dy = 0; dy <= 1; ++dy) {
                            for (int z = 2; z <= 4; ++z) g.cell[1][dy][z] = (z == 2 ? inner_mat : 4);
                        }
                        // z=1 bridge from dx=3 -> dx=2 -> dx=1 for dy=0,1
                        for (int dy = 0; dy <= 1; ++dy) {
                            g.cell[3][dy][0] = 2;
                            g.cell[3][dy][1] = 2;
                            g.cell[2][dy][1] = 4;
                            g.cell[1][dy][1] = inner_mat;
                        }
                        // Outer repairable wall at dx=3..(2+outer_th)
                        for (int dx = 3; dx < 3 + outer_th; ++dx) {
                            for (int dy = 0; dy <= dx; ++dy) {
                                if ((12 + dx - 11.5) + (12 + dy - 11.5) > 9.5 + (dx - 3)*1.5) continue;
                                for (int z = 0; z <= wh; ++z) {
                                    if (z == 0) g.cell[dx][dy][z] = 2;
                                    else if (z == 1 && g.cell[dx][dy][1] == 0) g.cell[dx][dy][z] = 1;
                                    else if (z >= 2) g.cell[dx][dy][z] = outer_mat;
                                }
                            }
                        }
                        for (int dx = 3; dx <= ram_r; ++dx) {
                            for (int dy = 0; dy <= dx; ++dy) {
                                if (g.cell[dx][dy][0] == 0 && (12+dx-11.5)+(12+dy-11.5) <= ram_r + 3.0)
                                    g.cell[dx][dy][0] = 5;
                            }
                        }
                        char buf[128];
                        std::snprintf(buf, sizeof(buf), "Hybrid im=%d om=%d oth=%d wh=%d rr=%d",
                                      inner_mat, outer_mat, outer_th, wh, ram_r);
                        try_cand(g, buf);
                    }
                }
            }
        }
    }

    std::sort(top_cands.begin(), top_cands.end(), [](const Candidate& a, const Candidate& b) {
        return a.score > b.score;
    });

    auto t2 = std::chrono::steady_clock::now();
    std::printf("Tested %zu valid parametric designs in %.2fs!\n",
                top_cands.size(), std::chrono::duration<double>(t2 - t1).count());
    for (int i = 0; i < std::min(15, (int)top_cands.size()); ++i) {
        double vsc = eval_parallel(top_cands[i].gen.decode(), val_ds, 1600, n_threads);
        std::printf("  #%2d: train=%.4f val=%.4f cost=%3d | %s\n",
                    i + 1, top_cands[i].score, vsc, top_cands[i].cost, top_cands[i].desc.c_str());
    }

    if (!top_cands.empty()) {
        save_fort_json("best_sweep.json", top_cands[0].gen.decode());
    }
    return 0;
}
