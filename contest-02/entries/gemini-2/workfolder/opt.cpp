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
        Cell q[8]; int head = 0, tail = 0;
        q[tail++] = {(int8_t)sx, (int8_t)sy, (int8_t)sz};
        type[sx][sy][sz] = EMPTY; hp[sx][sy][sz] = 0;
        while (head < tail) {
            Cell c = q[head++];
            if (tail == 8) break;
            for (int d = 0; d < 6; ++d) {
                int nx = c.x + fdx[d], ny = c.y + fdy[d], nz = c.z + fdz[d];
                if ((unsigned)nx < 24u && (unsigned)ny < 24u && (unsigned)nz < 10u && type[nx][ny][nz] == WOOD) {
                    type[nx][ny][nz] = EMPTY; hp[nx][ny][nz] = 0;
                    q[tail++] = {(int8_t)nx, (int8_t)ny, (int8_t)nz};
                    if (tail == 8) break;
                }
            }
        }
        enforce_support();
    }

    bool is_valid(const std::vector<BlockSpec>& specs, int& cost) {
        memset(type, 0, sizeof(type));
        cost = 0; max_z = 0;
        for (const auto& b : specs) {
            if ((unsigned)b.x >= 24u || (unsigned)b.y >= 24u || (unsigned)b.z >= 10u) return false;
            if (is_core(b.x, b.y, b.z)) return false;
            if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) return false;
            if (type[b.x][b.y][b.z] != EMPTY) return false;
            type[b.x][b.y][b.z] = b.type;
            cost += block_cost(b.type);
            if (b.z > max_z) max_z = b.z;
        }
        if (cost > 1000 || specs.empty()) return false;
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
                                enforce_support();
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

    double eval_single_thread(const std::vector<BlockSpec>& specs, const PreDataset& ds, int n_sieges, int& out_cost) {
        if (!is_valid(specs, out_cost)) return -1.0;
        int mz = max_z;
        long long tot = 0;
        for (int i = 0; i < n_sieges; ++i) tot += run_one(specs, out_cost, mz, ds, i);
        return (double)tot / n_sieges;
    }
};

// Codes:
// 0 = EMPTY
// 1 = WOOD (1 coin, 30 hp)
// 2 = STONE (3 coins, 80 hp)
// 3 = IRON (14 coins, 240 hp)
// 4 = CHK_3D: ((x + y + z) & 1) == 0 ? STONE : WOOD (avg 2.0c, 55hp, max burn 1)
// 5 = CHK_2D: ((x + y) & 1) == 0 ? STONE : WOOD (avg 2.0c, 55hp)
// 6 = CHK_W2S: ((x + y + z) % 3 == 0) ? STONE : WOOD (avg 1.67c, 46.7hp)
// 7 = CHK_W3S_2D: (((x & 1) == 0) && ((y & 1) == 0)) ? STONE : WOOD (avg 1.5c, 42.5hp; 75% wood!)
// 8 = SPOKE_WOOD: (x == 11 || x == 12 || y == 11 || y == 12 || ((x+y)&3)==0) ? STONE : WOOD (ram apron firebroken wood!)

struct Genotype {
    uint8_t cell[12][12][10];
    int order_mode = 0; // 0 = wall cols inner-first then ram inner-first; 1 = ram inner-first then wall; 2 = global z then inner-first

    Genotype() { memset(cell, 0, sizeof(cell)); }

    std::vector<BlockSpec> decode() const {
        uint8_t g[24][24][10];
        memset(g, 0, sizeof(g));
        for (int dx = 0; dx < 12; ++dx) {
            for (int dy = 0; dy <= dx; ++dy) {
                int ox = 12 + dx, oy = 12 + dy;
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
                        else if (code == 7) bt = (((x & 1) == 0) && ((y & 1) == 0)) ? STONE : WOOD;
                        else if (code == 8) bt = (((x + y) & 3) == 0 || x == 11 || y == 11) ? STONE : WOOD;
                        g[x][y][z] = bt;
                    }
                }
            }
        }

        // Remove any initially unsupported blocks automatically so mutations don't fail validity just from stray floating block!
        // Wait: pruning unsupported blocks during decode makes 100% of spatial mutations structurally valid!!
        {
            FastSim fs;
            memcpy(fs.type, g, sizeof(g));
            fs.max_z = 9;
            fs.enforce_support();
            memcpy(g, fs.type, sizeof(g));
        }

        struct ColItem { double prio; int x, y; };
        std::vector<BlockSpec> out;
        out.reserve(600);

        if (order_mode == 0 || order_mode == 1) {
            std::vector<ColItem> cols;
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    int col_h = -1;
                    for (int z = 0; z < 10; ++z) if (g[x][y][z] != EMPTY) col_h = z;
                    if (col_h < 0) continue;
                    double dist_eucl = std::hypot(x - 11.5, y - 11.5);
                    double p = dist_eucl;
                    if (x >= 11 && x <= 12 && y >= 11 && y <= 12) p -= 100.0;
                    else if (order_mode == 0 && col_h >= 2) p -= 30.0;
                    else if (order_mode == 1 && col_h == 0 && dist_eucl <= 6.5) p -= 25.0;
                    cols.push_back({p, x, y});
                }
            }
            std::sort(cols.begin(), cols.end(), [](const ColItem& a, const ColItem& b) { return a.prio < b.prio; });
            for (const auto& c : cols) {
                for (int z = 0; z < 10; ++z) {
                    if (g[c.x][c.y][z] != EMPTY) out.push_back({c.x, c.y, z, g[c.x][c.y][z]});
                }
            }
        } else {
            for (int z = 0; z < 10; ++z) {
                std::vector<ColItem> layer;
                for (int x = 0; x < 24; ++x)
                    for (int y = 0; y < 24; ++y)
                        if (g[x][y][z] != EMPTY) layer.push_back({std::hypot(x - 11.5, y - 11.5), x, y});
                std::sort(layer.begin(), layer.end(), [](const ColItem& a, const ColItem& b) { return a.prio < b.prio; });
                for (const auto& c : layer) out.push_back({c.x, c.y, z, g[c.x][c.y][z]});
            }
        }
        return out;
    }
};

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

Genotype make_seed_genotype(int variant) {
    Genotype g;
    // Base around our 8.26 Hybrid winner, with thicker cheaper ram aprons & variations!
    int inner_mat = (variant % 3 == 0) ? 2 : (variant % 3 == 1 ? 4 : 3);
    int outer_mat = (variant % 2 == 0) ? 4 : 6;
    int wh = 5 + (variant % 2);
    int ram_r = 8 + (variant % 4); // 8..11!
    int ram_code = (variant % 3 == 0) ? 8 : (variant % 3 == 1 ? 7 : 5);

    for (int z = 2; z <= 4; ++z) g.cell[0][0][z] = (z == 2 ? 2 : 4);
    for (int dy = 0; dy <= 1; ++dy) {
        for (int z = 2; z <= 4; ++z) g.cell[1][dy][z] = (z == 2 ? inner_mat : 4);
    }
    for (int dy = 0; dy <= 1; ++dy) {
        g.cell[3][dy][0] = 2;
        g.cell[3][dy][1] = 2;
        g.cell[2][dy][1] = 4;
        g.cell[1][dy][1] = (inner_mat == 3 ? 2 : inner_mat);
    }
    for (int dy = 0; dy <= 3; ++dy) {
        if ((12 + 3 - 11.5) + (12 + dy - 11.5) > 9.5) continue;
        for (int z = 0; z <= wh; ++z) {
            if (z == 0) g.cell[3][dy][z] = 2;
            else if (z == 1 && g.cell[3][dy][1] == 0) g.cell[3][dy][z] = 1;
            else if (z >= 2) g.cell[3][dy][z] = outer_mat;
        }
    }
    for (int dx = 3; dx <= ram_r && dx < 12; ++dx) {
        for (int dy = 0; dy <= dx; ++dy) {
            if (g.cell[dx][dy][0] == 0 && (12 + dx - 11.5) + (12 + dy - 11.5) <= ram_r + 3.5) {
                g.cell[dx][dy][0] = (dx <= 4) ? 5 : ram_code;
            }
        }
    }
    g.order_mode = variant % 3;
    return g;
}

int main(int argc, char** argv) {
    double run_seconds = (argc >= 2) ? std::atof(argv[1]) : 38.0;
    int n_threads = std::max(1, (int)std::thread::hardware_concurrency());

    PreDataset train_ds, val_ds, test_ds;
    train_ds.generate(250, 20261222ULL);
    val_ds.generate(800, 7777777ULL);
    test_ds.generate(3000, 31415926ULL);

    std::printf("Datasets ready. Running %d persistent SA/HC threads for %.0fs...\n", n_threads, run_seconds);

    struct GlobalBest {
        double val_score = -1.0;
        double train_score = -1.0;
        int cost = 0;
        Genotype gen;
    };
    GlobalBest gbest;
    std::mutex mtx;
    std::atomic<long long> total_evals{0};

    auto t_start = std::chrono::steady_clock::now();

    std::vector<std::thread> workers;
    for (int tid = 0; tid < n_threads; ++tid) {
        workers.emplace_back([&, tid]() {
            std::mt19937_64 rng(9000 + tid * 1337);
            FastSim sim;

            // Test 15 initial variations per thread to pick best starting point
            Genotype cur = make_seed_genotype(tid);
            int cur_cost = 0;
            double cur_sc = sim.eval_single_thread(cur.decode(), train_ds, 250, cur_cost);

            for (int v = 0; v < 12; ++v) {
                Genotype cand = make_seed_genotype(tid * 13 + v);
                // Random tweak
                int ccost = 0;
                double sc = sim.eval_single_thread(cand.decode(), train_ds, 250, ccost);
                if (sc > cur_sc) { cur = cand; cur_sc = sc; cur_cost = ccost; }
            }

            Genotype local_best = cur;
            double local_best_sc = cur_sc;

            auto check_global = [&](const Genotype& g, double tr_sc) {
                int vc = 0;
                double vsc = sim.eval_single_thread(g.decode(), val_ds, 800, vc);
                std::lock_guard<std::mutex> lk(mtx);
                if (vsc > gbest.val_score) {
                    gbest.val_score = vsc;
                    gbest.train_score = tr_sc;
                    gbest.cost = vc;
                    gbest.gen = g;
                    std::printf("[T%d %.1fs] NEW BEST val=%.4f (train=%.4f) cost=%d\n",
                                tid, std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count(),
                                vsc, tr_sc, vc);
                    std::fflush(stdout);
                }
            };
            if (cur_sc > 0) check_global(cur, cur_sc);

            static const uint8_t mats[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
            std::uniform_int_distribution<int> mat_dist(0, 8);
            std::uniform_real_distribution<double> u01(0.0, 1.0);

            int iter = 0;
            while (true) {
                double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
                if (elapsed >= run_seconds) break;
                double progress = elapsed / run_seconds;
                double temp = 0.06 * std::pow(0.03, progress); // 0.06 -> 0.0018

                Genotype nxt = cur;
                int mtype = rng() % 100;

                if (mtype < 45) {
                    // Single orbit cell mutation (focus mostly on dx <= 9, z <= 7)
                    int dx = (u01(rng) < 0.75) ? (rng() % 6) : (rng() % 12);
                    int dy = rng() % (dx + 1);
                    int z = (dx >= 5 && u01(rng) < 0.85) ? 0 : (rng() % 8);
                    nxt.cell[dx][dy][z] = mats[mat_dist(rng)];
                } else if (mtype < 70) {
                    // Column profile mutation: grow/shrink/change material of column (dx, dy)
                    int dx = rng() % 7;
                    int dy = rng() % (dx + 1);
                    int h = rng() % 8;
                    uint8_t m = mats[1 + (rng() % 7)]; // non-empty
                    uint8_t m_low = (rng() % 2 == 0) ? 1 : 2;
                    for (int z = 0; z < 9; ++z) {
                        if (z == 0 && dx <= 2) continue;
                        if (dx == 0 && dy == 0 && z <= 1) continue;
                        if (z <= h) {
                            if (z == 0) nxt.cell[dx][dy][z] = (m == 3 ? 2 : m);
                            else if (z == 1 && dx >= 3) nxt.cell[dx][dy][z] = m_low;
                            else nxt.cell[dx][dy][z] = m;
                        } else {
                            nxt.cell[dx][dy][z] = 0;
                        }
                    }
                } else if (mtype < 88) {
                    // Ram apron ring mutation at z=0
                    int dx = 3 + (rng() % 9);
                    uint8_t m = mats[mat_dist(rng)];
                    int dy_lim = rng() % (dx + 1);
                    for (int dy = 0; dy <= dy_lim; ++dy) {
                        nxt.cell[dx][dy][0] = m;
                    }
                } else if (mtype < 95) {
                    // Two simultaneous mutations (swap budget from one spot to another!)
                    int dx1 = rng() % 11, dy1 = rng() % (dx1 + 1), z1 = (dx1 >= 6) ? 0 : (rng() % 7);
                    int dx2 = rng() % 8, dy2 = rng() % (dx2 + 1), z2 = (dx2 >= 6) ? 0 : (rng() % 7);
                    nxt.cell[dx1][dy1][z1] = 0;
                    nxt.cell[dx2][dy2][z2] = mats[1 + (rng() % 8)];
                } else {
                    // Mutate repair order mode or pull towards global best
                    if (u01(rng) < 0.5) {
                        nxt.order_mode = rng() % 3;
                    } else {
                        std::lock_guard<std::mutex> lk(mtx);
                        if (gbest.val_score > 0) nxt = gbest.gen;
                        int dx = rng() % 8, dy = rng() % (dx + 1), z = rng() % 7;
                        nxt.cell[dx][dy][z] = mats[mat_dist(rng)];
                    }
                }

                int ncost = 0;
                auto specs = nxt.decode();
                double sc = sim.eval_single_thread(specs, train_ds, 250, ncost);
                total_evals.fetch_add(1, std::memory_order_relaxed);
                iter++;

                if (sc < 0) continue; // over budget or empty

                if (sc >= cur_sc || u01(rng) < std::exp((sc - cur_sc) / temp)) {
                    cur = nxt;
                    cur_sc = sc;
                    cur_cost = ncost;
                    if (sc > local_best_sc + 0.015) {
                        local_best = nxt;
                        local_best_sc = sc;
                        check_global(nxt, sc);
                    }
                }
            }
        });
    }

    for (auto& th : workers) th.join();

    std::printf("Total evaluations: %lld\n", total_evals.load());
    if (gbest.val_score > 0) {
        auto final_specs = gbest.gen.decode();
        // Evaluate on 3000-siege independent test set across threads!
        FastSim vsim;
        int fcost = 0;
        vsim.is_valid(final_specs, fcost);
        int mz = vsim.max_z;
        std::vector<long long> part(n_threads, 0);
        std::vector<std::thread> eworkers;
        for (int t = 0; t < n_threads; ++t) {
            eworkers.emplace_back([&, t]() {
                FastSim ls;
                long long s = 0;
                for (int i = t; i < 3000; i += n_threads) s += ls.run_one(final_specs, fcost, mz, test_ds, i);
                part[t] = s;
            });
        }
        long long sum = 0;
        for (int t = 0; t < n_threads; ++t) { eworkers[t].join(); sum += part[t]; }
        std::printf("CHAMPION: val=%.4f | independent_test_3000=%.4f | blocks=%zu | cost=%d | repair_bank=%d\n",
                    gbest.val_score, (double)sum / 3000.0, final_specs.size(), fcost, 1000 - fcost);
        save_fort_json("best_opt.json", final_specs);
    }
    return 0;
}
