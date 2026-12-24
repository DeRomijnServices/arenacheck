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
#include <sstream>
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

struct BlockSpec { int x, y, z; uint8_t type; };

static inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}
static inline bool is_on_core_top(int x, int y, int z) {
    return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12);
}

struct Cell { int8_t x, y, z; };
struct PreShot { uint8_t kind, ncells; int16_t dmg; uint32_t offset; };
struct PreWave { uint32_t shot_start; uint16_t nshots; };
struct PreSiege { PreWave waves[40]; };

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
        double a = 3.0 - 4.0 * h_mid, b = 4.0 * h_mid - 2.5, c = 0.5;
        double disc = b * b - 4.0 * a * c;
        double u_end = (-b - std::sqrt(disc)) / (2.0 * a);
        double dx = xt - x0, dy = yt - y0;
        if (dx > 1e-12) { double ux = (24.0 - x0) / dx; if (ux >= 0.0 && ux < u_end) u_end = ux; }
        else if (dx < -1e-12) { double ux = (0.0 - x0) / dx; if (ux >= 0.0 && ux < u_end) u_end = ux; }
        if (dy > 1e-12) { double uy = (24.0 - y0) / dy; if (uy >= 0.0 && uy < u_end) u_end = uy; }
        else if (dy < -1e-12) { double uy = (0.0 - y0) / dy; if (uy >= 0.0 && uy < u_end) u_end = uy; }

        double us[96]; int nu = 0;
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
            if (is_core(cx, cy, cz)) break;
        }
        return ncells;
    }

    static int trace_ram(double x0, double y0, double xt, double yt, Cell* out_cells) {
        double dx = xt - x0, dy = yt - y0;
        double us[64]; int nu = 0;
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
        cells.reserve((size_t)num_sieges * 22000);
        Cell buf[96];
        std::vector<int> kinds;
        for (int s = 0; s < num_sieges; ++s) {
            for (int w = 1; w <= 40; ++w) {
                uint32_t w_start = (uint32_t)shots.size();
                int nb = 4 + w, nf = (w % 2 == 0) ? w : 0;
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
    int z1_xmin, z1_xmax, z1_ymin, z1_ymax; // bounding box of z >= 1 blocks!

    int enforce_support_fast() {
        if (max_z == 0 || z1_xmin > z1_xmax) return 0;
        int removed = 0;
        uint8_t prev_dist[24][24];
        uint8_t cur_dist[24][24];
        static const int dx[4] = {1, -1, 0, 0};
        static const int dy[4] = {0, 0, 1, -1};

        int x0 = std::max(0, z1_xmin - 1), x1 = std::min(23, z1_xmax + 1);
        int y0 = std::max(0, z1_ymin - 1), y1 = std::min(23, z1_ymax + 1);

        // Layer z = 0 ALWAYS has dist = 0 where standing, 99 where empty!
        for (int x = x0; x <= x1; ++x) {
            for (int y = y0; y <= y1; ++y) {
                prev_dist[x][y] = (type[x][y][0] != EMPTY) ? 0 : 99;
            }
        }

        for (int z = 1; z <= max_z; ++z) {
            bool any_0 = false, any_1 = false, any_blk = false;
            for (int x = x0; x <= x1; ++x) {
                for (int y = y0; y <= y1; ++y) {
                    if (type[x][y][z] == EMPTY) {
                        cur_dist[x][y] = 99;
                    } else {
                        any_blk = true;
                        uint8_t d = is_on_core_top(x, y, z) ? 0 : prev_dist[x][y];
                        cur_dist[x][y] = d;
                        if (d == 0) any_0 = true;
                        else if (d == 1) any_1 = true;
                    }
                }
            }
            if (!any_blk) {
                for (int x = x0; x <= x1; ++x)
                    for (int y = y0; y <= y1; ++y) prev_dist[x][y] = 99;
                continue;
            }
            if (any_0) {
                for (int x = z1_xmin; x <= z1_xmax; ++x) {
                    for (int y = z1_ymin; y <= z1_ymax; ++y) {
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
                for (int x = z1_xmin; x <= z1_xmax; ++x) {
                    for (int y = z1_ymin; y <= z1_ymax; ++y) {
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
            for (int x = z1_xmin; x <= z1_xmax; ++x) {
                for (int y = z1_ymin; y <= z1_ymax; ++y) {
                    if (type[x][y][z] != EMPTY && cur_dist[x][y] > 2) {
                        type[x][y][z] = EMPTY;
                        hp[x][y][z] = 0;
                        cur_dist[x][y] = 99;
                        removed++;
                    }
                }
            }
            for (int x = x0; x <= x1; ++x)
                for (int y = y0; y <= y1; ++y) prev_dist[x][y] = cur_dist[x][y];
        }
        return removed;
    }

    inline bool might_give_support(int cx, int cy, int cz) const {
        if (cz + 1 <= max_z && type[cx][cy][cz + 1] != EMPTY) return true;
        if (cz == 0) return false; // z=0 never supports sideways!
        if (cx + 1 < 24 && type[cx + 1][cy][cz] != EMPTY) return true;
        if (cx - 1 >= 0 && type[cx - 1][cy][cz] != EMPTY) return true;
        if (cy + 1 < 24 && type[cx][cy + 1][cz] != EMPTY) return true;
        if (cy - 1 >= 0 && type[cx][cy - 1][cz] != EMPTY) return true;
        return false;
    }

    void fire_spread(int sx, int sy, int sz) {
        static const int fdx[6] = {0, 1, -1, 0, 0, 0};
        static const int fdy[6] = {0, 0, 0, 1, -1, 0};
        static const int fdz[6] = {1, 0, 0, 0, 0, -1};
        Cell q[8]; int head = 0, tail = 0;
        q[tail++] = {(int8_t)sx, (int8_t)sy, (int8_t)sz};
        type[sx][sy][sz] = EMPTY; hp[sx][sy][sz] = 0;
        bool need_sup = might_give_support(sx, sy, sz);
        while (head < tail) {
            Cell c = q[head++];
            if (tail == 8) break;
            for (int d = 0; d < 6; ++d) {
                int nx = c.x + fdx[d], ny = c.y + fdy[d], nz = c.z + fdz[d];
                if ((unsigned)nx < 24u && (unsigned)ny < 24u && (unsigned)nz < 10u && type[nx][ny][nz] == WOOD) {
                    type[nx][ny][nz] = EMPTY; hp[nx][ny][nz] = 0;
                    if (!need_sup && (nz > 0 || (nz + 1 <= max_z && type[nx][ny][1] != EMPTY))) need_sup = true;
                    q[tail++] = {(int8_t)nx, (int8_t)ny, (int8_t)nz};
                    if (tail == 8) break;
                }
            }
        }
        if (need_sup) enforce_support_fast();
    }

    bool prepare(const std::vector<BlockSpec>& specs, int& cost) {
        memset(type, 0, sizeof(type));
        cost = 0; max_z = 0;
        z1_xmin = 24; z1_xmax = -1; z1_ymin = 24; z1_ymax = -1;
        for (const auto& b : specs) {
            if ((unsigned)b.x >= 24u || (unsigned)b.y >= 24u || (unsigned)b.z >= 10u) return false;
            if (is_core(b.x, b.y, b.z)) return false;
            if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) return false;
            if (type[b.x][b.y][b.z] != EMPTY) return false;
            type[b.x][b.y][b.z] = b.type;
            cost += block_cost(b.type);
            if (b.z > max_z) max_z = b.z;
            if (b.z >= 1) {
                if (b.x < z1_xmin) z1_xmin = b.x;
                if (b.x > z1_xmax) z1_xmax = b.x;
                if (b.y < z1_ymin) z1_ymin = b.y;
                if (b.y > z1_ymax) z1_ymax = b.y;
            }
        }
        if (cost > 1000 || specs.empty()) return false;
        return enforce_support_fast() == 0;
    }

    int run_one(const std::vector<BlockSpec>& specs, int initial_cost, const PreDataset& ds, int siege_idx) {
        memset(type, 0, sizeof(type));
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
                if (sh.kind != 1) {
                    int dmg = sh.dmg;
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y, cz = path[i].z;
                        if (is_core(cx, cy, cz)) { core_hp -= dmg; break; }
                        if (type[cx][cy][cz] != EMPTY) {
                            if (hp[cx][cy][cz] > dmg) { hp[cx][cy][cz] -= dmg; break; }
                            else {
                                dmg -= hp[cx][cy][cz];
                                type[cx][cy][cz] = EMPTY; hp[cx][cy][cz] = 0;
                                if (might_give_support(cx, cy, cz)) enforce_support_fast();
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) return w;
                } else {
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y, cz = path[i].z;
                        if (is_core(cx, cy, cz)) break;
                        if (type[cx][cy][cz] != EMPTY) {
                            if (type[cx][cy][cz] == WOOD) fire_spread(cx, cy, cz);
                            break;
                        }
                    }
                }
            }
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

    double eval_two_stage(const std::vector<BlockSpec>& specs, const PreDataset& ds, int n_fast, int n_full, double cutoff, int& out_cost) {
        if (!prepare(specs, out_cost)) return -1.0;
        long long tot = 0;
        for (int i = 0; i < n_fast; ++i) tot += run_one(specs, out_cost, ds, i);
        double fast_mean = (double)tot / n_fast;
        if (fast_mean < cutoff) return fast_mean - 0.5; // reject early!
        for (int i = n_fast; i < n_full; ++i) tot += run_one(specs, out_cost, ds, i);
        return (double)tot / n_full;
    }

    double eval_exact(const std::vector<BlockSpec>& specs, const PreDataset& ds, int n_full, int& out_cost) {
        if (!prepare(specs, out_cost)) return -1.0;
        long long tot = 0;
        for (int i = 0; i < n_full; ++i) tot += run_one(specs, out_cost, ds, i);
        return (double)tot / n_full;
    }
};

struct DirectGrid {
    uint8_t g[24][24][10];
    int order_mode = 0; // 0..4

    DirectGrid() { memset(g, 0, sizeof(g)); }

    void apply_d4(int dx, int dy, int z, uint8_t code) {
        int ox = 12 + dx, oy = 12 + dy;
        int pts[8][2] = {
            {ox, oy}, {23 - ox, oy}, {ox, 23 - oy}, {23 - ox, 23 - oy},
            {oy, ox}, {23 - oy, ox}, {oy, 23 - ox}, {23 - oy, 23 - ox}
        };
        for (int p = 0; p < 8; ++p) {
            int x = pts[p][0], y = pts[p][1];
            if (is_core(x, y, z)) continue;
            if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) continue;
            uint8_t bt = EMPTY;
            if (code <= 3) bt = code;
            else if (code == 4) bt = (((x + y + z) & 1) == 0) ? STONE : WOOD;
            else if (code == 5) bt = (((x + y) & 1) == 0) ? STONE : WOOD;
            else if (code == 6) bt = (((x + y + z) % 3) == 0) ? STONE : WOOD;
            else if (code == 7) bt = (((x & 1) == 0) && ((y & 1) == 0)) ? STONE : WOOD;
            else if (code == 8) bt = (((x + y) & 3) == 0 || x == 11 || y == 11) ? STONE : WOOD;
            else if (code == 9) bt = (((x + y + z) & 1) == 1) ? STONE : WOOD; // opposite phase 3D checker!
            g[x][y][z] = bt;
        }
    }

    std::vector<BlockSpec> decode() const {
        FastSim fs;
        memcpy(fs.type, g, sizeof(g));
        fs.max_z = 9;
        fs.z1_xmin = 0; fs.z1_xmax = 23; fs.z1_ymin = 0; fs.z1_ymax = 23;
        fs.enforce_support_fast();

        struct ColItem { double prio; int x, y; };
        std::vector<BlockSpec> out;
        out.reserve(600);

        if (order_mode <= 3) {
            std::vector<ColItem> cols;
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    int col_h = -1;
                    for (int z = 0; z < 10; ++z) if (fs.type[x][y][z] != EMPTY) col_h = z;
                    if (col_h < 0) continue;
                    double dist_eucl = std::hypot(x - 11.5, y - 11.5);
                    double p = dist_eucl;
                    if (x >= 11 && x <= 12 && y >= 11 && y <= 12) p -= 100.0;
                    else if (order_mode == 0 && col_h >= 2) p -= 30.0;
                    else if (order_mode == 1 && col_h == 0 && dist_eucl <= 6.5) p -= 25.0;
                    else if (order_mode == 2) {
                        // Balance inner ram ring r=3..4 AND main wall together by pure Euclidean distance!
                        p = dist_eucl - (col_h >= 2 ? 4.0 : 0.0);
                    } else if (order_mode == 3) {
                        // Cardinal corridors (x in 10..13 or y in 10..13) prioritized over diagonals!
                        bool card = (x >= 10 && x <= 13) || (y >= 10 && y <= 13);
                        p = dist_eucl - (col_h >= 2 ? 25.0 : 0.0) - (card ? 2.5 : 0.0);
                    }
                    cols.push_back({p, x, y});
                }
            }
            std::sort(cols.begin(), cols.end(), [](const ColItem& a, const ColItem& b) { return a.prio < b.prio; });
            for (const auto& c : cols) {
                for (int z = 0; z < 10; ++z) {
                    if (fs.type[c.x][c.y][z] != EMPTY) out.push_back({c.x, c.y, z, fs.type[c.x][c.y][z]});
                }
            }
        } else {
            for (int z = 0; z < 10; ++z) {
                std::vector<ColItem> layer;
                for (int x = 0; x < 24; ++x)
                    for (int y = 0; y < 24; ++y)
                        if (fs.type[x][y][z] != EMPTY) layer.push_back({std::hypot(x - 11.5, y - 11.5), x, y});
                std::sort(layer.begin(), layer.end(), [](const ColItem& a, const ColItem& b) { return a.prio < b.prio; });
                for (const auto& c : layer) out.push_back({c.x, c.y, z, fs.type[c.x][c.y][z]});
            }
        }
        return out;
    }
};

bool load_seed_json(const std::string& fname, DirectGrid& dg) {
    std::ifstream f(fname);
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf();
    std::string s = ss.str();
    size_t pos = s.find('[');
    if (pos == std::string::npos) return false;
    while (true) {
        size_t ob = s.find('{', pos), cb_arr = s.find(']', pos);
        if (ob == std::string::npos || (cb_arr != std::string::npos && cb_arr < ob)) break;
        size_t cb = s.find('}', ob);
        std::string obj = s.substr(ob, cb - ob + 1);
        auto gi = [&](const char* k) {
            size_t kp = obj.find(std::string("\"") + k + "\"");
            kp = obj.find(':', kp) + 1;
            return (int)std::strtol(obj.c_str() + kp, nullptr, 10);
        };
        int x = gi("x"), y = gi("y"), z = gi("z");
        uint8_t t = (obj.find("\"wood\"") != std::string::npos) ? WOOD :
                    (obj.find("\"stone\"") != std::string::npos) ? STONE : IRON;
        dg.g[x][y][z] = t;
        pos = cb + 1;
    }
    return true;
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

int main(int argc, char** argv) {
    double run_seconds = (argc >= 2) ? std::atof(argv[1]) : 55.0;
    int n_threads = std::max(1, (int)std::thread::hardware_concurrency());

    DirectGrid seed_dg;
    if (!load_seed_json("best_opt.json", seed_dg)) {
        std::cerr << "Failed to load best_opt.json\n";
        return 1;
    }

    PreDataset train_ds, val_ds, test_ds;
    train_ds.generate(300, 555555ULL);
    val_ds.generate(1000, 888888ULL);
    test_ds.generate(3000, 31415926ULL);

    struct GlobalBest {
        double val_score = -1.0;
        double train_score = -1.0;
        int cost = 0;
        DirectGrid dg;
    } gbest;

    {
        FastSim fs;
        int c = 0;
        auto sp = seed_dg.decode();
        gbest.train_score = fs.eval_exact(sp, train_ds, 300, c);
        gbest.val_score = fs.eval_exact(sp, val_ds, 1000, c);
        gbest.cost = c;
        gbest.dg = seed_dg;
        std::printf("Loaded seed: train=%.4f val=%.4f cost=%d. Running %d fast threads for %.0fs...\n",
                    gbest.train_score, gbest.val_score, c, n_threads, run_seconds);
    }

    std::mutex mtx;
    std::atomic<long long> total_evals{0};
    auto t_start = std::chrono::steady_clock::now();

    std::vector<std::thread> workers;
    for (int tid = 0; tid < n_threads; ++tid) {
        workers.emplace_back([&, tid]() {
            std::mt19937_64 rng(77000 + tid * 4999);
            FastSim sim;

            DirectGrid cur = seed_dg;
            cur.order_mode = tid % 5;
            int cur_cost = 0;
            double cur_sc = sim.eval_exact(cur.decode(), train_ds, 300, cur_cost);
            double local_best_sc = cur_sc;

            std::uniform_int_distribution<int> mat_dist(0, 9);
            std::uniform_real_distribution<double> u01(0.0, 1.0);

            int stag = 0;
            while (true) {
                double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
                if (elapsed >= run_seconds) break;
                double progress = elapsed / run_seconds;
                double temp = 0.045 * std::pow(0.02, progress);

                // Re-sync stagnant threads to global best periodically
                if (stag > 400) {
                    std::lock_guard<std::mutex> lk(mtx);
                    cur = gbest.dg;
                    cur_sc = gbest.train_score;
                    stag = 0;
                }

                DirectGrid nxt = cur;
                int mtype = rng() % 100;

                if (mtype < 50) {
                    int dx = (u01(rng) < 0.75) ? (rng() % 6) : (rng() % 12);
                    int dy = rng() % (dx + 1);
                    int z = (dx >= 5 && u01(rng) < 0.85) ? 0 : (rng() % 8);
                    nxt.apply_d4(dx, dy, z, (uint8_t)mat_dist(rng));
                } else if (mtype < 75) {
                    // Swap budget: clear one orbit, add/upgrade another!
                    int dx1 = rng() % 12, dy1 = rng() % (dx1 + 1), z1 = (dx1 >= 5) ? 0 : (rng() % 8);
                    int dx2 = rng() % 10, dy2 = rng() % (dx2 + 1), z2 = (dx2 >= 5) ? 0 : (rng() % 7);
                    nxt.apply_d4(dx1, dy1, z1, 0);
                    nxt.apply_d4(dx2, dy2, z2, (uint8_t)(1 + (rng() % 9)));
                } else if (mtype < 90) {
                    // Column tweak
                    int dx = rng() % 6, dy = rng() % (dx + 1);
                    int h = rng() % 7;
                    uint8_t m = (uint8_t)(1 + (rng() % 9));
                    for (int z = 1; z <= 7; ++z) {
                        if (dx == 0 && dy == 0 && z == 1) continue;
                        nxt.apply_d4(dx, dy, z, (z <= h) ? m : 0);
                    }
                } else {
                    nxt.order_mode = rng() % 5;
                    int dx = rng() % 8, dy = rng() % (dx + 1), z = (dx >= 5) ? 0 : (rng() % 7);
                    nxt.apply_d4(dx, dy, z, (uint8_t)mat_dist(rng));
                }

                int ncost = 0;
                auto specs = nxt.decode();
                double sc = sim.eval_two_stage(specs, train_ds, 90, 300, cur_sc - 0.14, ncost);
                total_evals.fetch_add(1, std::memory_order_relaxed);

                if (sc < 0) { stag++; continue; }

                if (sc >= cur_sc || u01(rng) < std::exp((sc - cur_sc) / temp)) {
                    cur = nxt;
                    cur_sc = sc;
                    cur_cost = ncost;
                    if (sc > local_best_sc + 0.008) {
                        local_best_sc = sc;
                        stag = 0;
                        int vc = 0;
                        double vsc = sim.eval_exact(specs, val_ds, 1000, vc);
                        std::lock_guard<std::mutex> lk(mtx);
                        if (vsc > gbest.val_score) {
                            gbest.val_score = vsc;
                            gbest.train_score = sc;
                            gbest.cost = vc;
                            gbest.dg = nxt;
                            std::printf("[T%d %.1fs] NEW BEST val=%.4f (train=%.4f) cost=%d order=%d\n",
                                        tid, elapsed, vsc, sc, vc, nxt.order_mode);
                            std::fflush(stdout);
                        }
                    } else {
                        stag++;
                    }
                } else {
                    stag++;
                }
            }
        });
    }

    for (auto& th : workers) th.join();
    std::printf("Total evaluations: %lld\n", total_evals.load());

    auto final_specs = gbest.dg.decode();
    FastSim vsim; int fcost = 0; vsim.prepare(final_specs, fcost);
    std::vector<long long> part(n_threads, 0);
    std::vector<std::thread> eworkers;
    for (int t = 0; t < n_threads; ++t) {
        eworkers.emplace_back([&, t]() {
            FastSim ls = vsim;
            long long s = 0;
            for (int i = t; i < 3000; i += n_threads) s += ls.run_one(final_specs, fcost, test_ds, i);
            part[t] = s;
        });
    }
    long long sum = 0;
    for (int t = 0; t < n_threads; ++t) { eworkers[t].join(); sum += part[t]; }
    std::printf("CHAMPION2: val=%.4f | independent_test_3000=%.4f | blocks=%zu | cost=%d | repair_bank=%d\n",
                gbest.val_score, (double)sum / 3000.0, final_specs.size(), fcost, 1000 - fcost);
    save_fort_json("best_opt2.json", final_specs);
    return 0;
}
