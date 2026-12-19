#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <random>

// Cell encoding: idx = (z * 24 + y) * 24 + x, 0..5759
// Core cell marker: -1

static inline int cell_idx(int x, int y, int z) {
    return (z * 24 + y) * 24 + x;
}

static inline bool is_core(int x, int y, int z) {
    return (z <= 1) && (x == 11 || x == 12) && (y == 11 || y == 12);
}

enum ShotType : uint8_t {
    SHOT_BOULDER = 0,
    SHOT_FIRE = 1,
    SHOT_RAM = 2
};

struct Shot {
    ShotType type;
    uint16_t dmg;
    uint32_t path_offset;
    uint16_t path_len;
};

struct WaveData {
    uint32_t shot_offset;
    uint16_t shot_len;
};

struct SiegeDataset {
    int num_sieges;
    std::vector<int16_t> paths;       // -1 for core, 0..5759 for grid cell
    std::vector<Shot> shots;          // 40 waves per siege
    std::vector<WaveData> waves;      // num_sieges * 40
};

static void trace_parabola(double x0, double y0, double xt, double yt, double h_mid, std::vector<int16_t>& out) {
    double dx = xt - x0;
    double dy = yt - y0;
    double b = 4.0 * h_mid - 2.5;
    double a = 3.0 - 4.0 * h_mid; // always < 0
    double disc = b * b - 2.0 * a; // b^2 - 4*a*0.5
    double t_end = (-b - std::sqrt(disc)) / (2.0 * a); // positive root since a < 0
    double t_start = 0.0;

    if (std::abs(dx) > 1e-12) {
        double tx0 = (0.0 - x0) / dx;
        double tx1 = (24.0 - x0) / dx;
        if (tx0 > tx1) std::swap(tx0, tx1);
        t_start = std::max(t_start, tx0);
        t_end = std::min(t_end, tx1);
    } else if (x0 < 0.0 || x0 > 24.0) {
        return;
    }
    if (std::abs(dy) > 1e-12) {
        double ty0 = (0.0 - y0) / dy;
        double ty1 = (24.0 - y0) / dy;
        if (ty0 > ty1) std::swap(ty0, ty1);
        t_start = std::max(t_start, ty0);
        t_end = std::min(t_end, ty1);
    } else if (y0 < 0.0 || y0 > 24.0) {
        return;
    }
    if (t_start >= t_end) return;

    double ts[80];
    int nts = 0;
    ts[nts++] = t_start;
    ts[nts++] = t_end;

    if (std::abs(dx) > 1e-12) {
        for (int k = 1; k <= 23; ++k) {
            double t = (k - x0) / dx;
            if (t > t_start && t < t_end) ts[nts++] = t;
        }
    }
    if (std::abs(dy) > 1e-12) {
        for (int k = 1; k <= 23; ++k) {
            double t = (k - y0) / dy;
            if (t > t_start && t < t_end) ts[nts++] = t;
        }
    }
    for (int k = 1; k <= 9; ++k) {
        double d = b * b - 4.0 * a * (0.5 - k);
        if (d > 0.0) {
            double sd = std::sqrt(d);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > t_start && t1 < t_end) ts[nts++] = t1;
            if (t2 > t_start && t2 < t_end) ts[nts++] = t2;
        }
    }
    std::sort(ts, ts + nts);

    int16_t prev = -2;
    for (int i = 0; i + 1 < nts; ++i) {
        if (ts[i + 1] - ts[i] <= 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + dx * tm);
        int iy = (int)std::floor(y0 + dy * tm);
        int iz = (int)std::floor(a * tm * tm + b * tm + 0.5);
        if (ix < 0) ix = 0; else if (ix > 23) ix = 23;
        if (iy < 0) iy = 0; else if (iy > 23) iy = 23;
        if (iz < 0 || iz > 9) continue;
        int16_t c = is_core(ix, iy, iz) ? -1 : (int16_t)cell_idx(ix, iy, iz);
        if (c != prev) {
            out.push_back(c);
            prev = c;
            if (c == -1) break; // stops at core
        }
    }
}

static void trace_ram(double x0, double y0, double xr, double yr, std::vector<int16_t>& out) {
    double dx = xr - x0;
    double dy = yr - y0;
    double ts[60];
    int nts = 0;
    ts[nts++] = 0.0;
    ts[nts++] = 1.0;
    if (std::abs(dx) > 1e-12) {
        for (int k = 1; k <= 23; ++k) {
            double t = (k - x0) / dx;
            if (t > 0.0 && t < 1.0) ts[nts++] = t;
        }
    }
    if (std::abs(dy) > 1e-12) {
        for (int k = 1; k <= 23; ++k) {
            double t = (k - y0) / dy;
            if (t > 0.0 && t < 1.0) ts[nts++] = t;
        }
    }
    std::sort(ts, ts + nts);
    int16_t prev = -2;
    for (int i = 0; i + 1 < nts; ++i) {
        if (ts[i + 1] - ts[i] <= 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + dx * tm);
        int iy = (int)std::floor(y0 + dy * tm);
        if (ix < 0) ix = 0; else if (ix > 23) ix = 23;
        if (iy < 0) iy = 0; else if (iy > 23) iy = 23;
        int16_t c = is_core(ix, iy, 0) ? -1 : (int16_t)cell_idx(ix, iy, 0);
        if (c != prev) {
            out.push_back(c);
            prev = c;
            if (c == -1) break;
        }
    }
}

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

extern "C" {

void* create_dataset(int num_sieges, uint64_t seed) {
    auto* ds = new SiegeDataset();
    ds->num_sieges = num_sieges;
    ds->waves.reserve(num_sieges * 40);
    ds->shots.reserve(num_sieges * 1426);
    ds->paths.reserve(num_sieges * 1426 * 16);

    std::mt19937_64 rng(seed);
    std::normal_distribution<double> norm_boulder(0.0, 1.6);
    std::normal_distribution<double> norm_fire(0.0, 2.4);
    std::uniform_real_distribution<double> h_dist(3.0, 9.0);
    std::uniform_real_distribution<double> ram_dist(11.1, 12.9);

    std::vector<int16_t> tmp_path;
    tmp_path.reserve(64);

    for (int s = 0; s < num_sieges; ++s) {
        for (int n = 1; n <= 40; ++n) {
            WaveData wd;
            wd.shot_offset = (uint32_t)ds->shots.size();

            int nb = 4 + n;
            int nf = (n % 2 == 0) ? n : 0;
            int nr = (n % 3 == 0) ? 2 : 0;

            std::vector<ShotType> order;
            order.reserve(nb + nf);
            for (int i = 0; i < nb; ++i) order.push_back(SHOT_BOULDER);
            for (int i = 0; i < nf; ++i) order.push_back(SHOT_FIRE);
            std::shuffle(order.begin(), order.end(), rng);

            for (ShotType st : order) {
                double x0, y0;
                sample_edge(rng, x0, y0);
                double sd_x = (st == SHOT_BOULDER) ? norm_boulder(rng) : norm_fire(rng);
                double sd_y = (st == SHOT_BOULDER) ? norm_boulder(rng) : norm_fire(rng);
                double h_mid = h_dist(rng);
                tmp_path.clear();
                trace_parabola(x0, y0, 12.0 + sd_x, 12.0 + sd_y, h_mid, tmp_path);

                Shot sh;
                sh.type = st;
                sh.dmg = (st == SHOT_BOULDER) ? (uint16_t)(60 + 6 * n) : 0;
                sh.path_offset = (uint32_t)ds->paths.size();
                sh.path_len = (uint16_t)tmp_path.size();
                ds->paths.insert(ds->paths.end(), tmp_path.begin(), tmp_path.end());
                ds->shots.push_back(sh);
            }

            for (int i = 0; i < nr; ++i) {
                double x0, y0;
                sample_edge(rng, x0, y0);
                double xr = ram_dist(rng);
                double yr = ram_dist(rng);
                tmp_path.clear();
                trace_ram(x0, y0, xr, yr, tmp_path);

                Shot sh;
                sh.type = SHOT_RAM;
                sh.dmg = (uint16_t)(200 + 20 * n);
                sh.path_offset = (uint32_t)ds->paths.size();
                sh.path_len = (uint16_t)tmp_path.size();
                ds->paths.insert(ds->paths.end(), tmp_path.begin(), tmp_path.end());
                ds->shots.push_back(sh);
            }

            wd.shot_len = (uint16_t)(ds->shots.size() - wd.shot_offset);
            ds->waves.push_back(wd);
        }
    }
    return ds;
}

void free_dataset(void* ptr) {
    delete static_cast<SiegeDataset*>(ptr);
}

// Block types: 1 = wood (cost 1, str 30), 2 = stone (cost 3, str 80), 3 = iron (cost 14, str 240)
static const int BLOCK_COST[4] = {0, 1, 3, 14};
static const int16_t BLOCK_STR[4] = {0, 30, 80, 240};

struct CompiledFort {
    int n;
    int initial_cost;
    bool valid;
    int cell_to_id[5760];
    int id_to_cell[1024];
    uint8_t btype[1024];
    int16_t bstr[1024];
    uint8_t bcost[1024];
    bool is_root[1024];       // z == 0 or on top of core
    int below_id[1024];       // -2 = ground/core (always ok), -1 = empty air (never repairable!), >=0 = block id
    int up_id[1024];          // >=0 or -1
    int side_id[1024][4];     // +x, -x, +y, -y
    int fire_nb[1024][6];     // up, +x, -x, +y, -y, down (only valid if neighbor is ALSO wood!)
};

static bool compile_fort(int n, const int* xs, const int* ys, const int* zs, const int* types, CompiledFort& cf) {
    cf.n = n;
    cf.valid = false;
    if (n < 0 || n > 1000) return false;
    std::memset(cf.cell_to_id, -1, sizeof(cf.cell_to_id));
    int cost = 0;
    for (int i = 0; i < n; ++i) {
        int x = xs[i], y = ys[i], z = zs[i], t = types[i];
        if (x < 0 || x > 23 || y < 0 || y > 23 || z < 0 || z > 9) return false;
        if (t < 1 || t > 3) return false;
        if (is_core(x, y, z)) return false;
        int c = cell_idx(x, y, z);
        if (cf.cell_to_id[c] != -1) return false;
        cost += BLOCK_COST[t];
        if (cost > 1000) return false;
        cf.cell_to_id[c] = i;
        cf.id_to_cell[i] = c;
        cf.btype[i] = (uint8_t)t;
        cf.bstr[i] = BLOCK_STR[t];
        cf.bcost[i] = (uint8_t)BLOCK_COST[t];
        cf.is_root[i] = (z == 0) || (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12));
    }
    cf.initial_cost = cost;

    for (int i = 0; i < n; ++i) {
        int c = cf.id_to_cell[i];
        int x = c % 24;
        int y = (c / 24) % 24;
        int z = c / (24 * 24);

        if (cf.is_root[i]) {
            cf.below_id[i] = -2;
        } else {
            cf.below_id[i] = cf.cell_to_id[cell_idx(x, y, z - 1)];
        }

        cf.up_id[i] = (z < 9) ? cf.cell_to_id[cell_idx(x, y, z + 1)] : -1;
        cf.side_id[i][0] = (x < 23) ? cf.cell_to_id[cell_idx(x + 1, y, z)] : -1;
        cf.side_id[i][1] = (x > 0)  ? cf.cell_to_id[cell_idx(x - 1, y, z)] : -1;
        cf.side_id[i][2] = (y < 23) ? cf.cell_to_id[cell_idx(x, y + 1, z)] : -1;
        cf.side_id[i][3] = (y > 0)  ? cf.cell_to_id[cell_idx(x, y - 1, z)] : -1;

        // Fire neighbors: up, +x, -x, +y, -y, down
        int fnb[6];
        fnb[0] = cf.up_id[i];
        fnb[1] = cf.side_id[i][0];
        fnb[2] = cf.side_id[i][1];
        fnb[3] = cf.side_id[i][2];
        fnb[4] = cf.side_id[i][3];
        fnb[5] = (z > 0 && !is_core(x, y, z - 1)) ? cf.cell_to_id[cell_idx(x, y, z - 1)] : -1;
        for (int d = 0; d < 6; ++d) {
            int nb = fnb[d];
            cf.fire_nb[i][d] = (nb >= 0 && cf.btype[nb] == 1) ? nb : -1;
        }
    }

    // Check initial support
    uint8_t vis[1024];
    std::memset(vis, 0, n);
    int q0[1024], q1[1024], q2[1024];
    int n0 = 0, n1 = 0, n2 = 0;
    for (int i = 0; i < n; ++i) {
        if (cf.is_root[i]) {
            vis[i] = 1;
            q0[n0++] = i;
        }
    }
    for (int h = 0; h < n0; ++h) {
        int u = q0[h];
        int up = cf.up_id[u];
        if (up >= 0 && !vis[up]) { vis[up] = 1; q0[n0++] = up; }
    }
    for (int h = 0; h < n0; ++h) {
        int u = q0[h];
        for (int d = 0; d < 4; ++d) {
            int v = cf.side_id[u][d];
            if (v >= 0 && !vis[v]) { vis[v] = 1; q1[n1++] = v; }
        }
    }
    for (int h = 0; h < n1; ++h) {
        int u = q1[h];
        int up = cf.up_id[u];
        if (up >= 0 && !vis[up]) { vis[up] = 1; q1[n1++] = up; }
    }
    for (int h = 0; h < n1; ++h) {
        int u = q1[h];
        for (int d = 0; d < 4; ++d) {
            int v = cf.side_id[u][d];
            if (v >= 0 && !vis[v]) { vis[v] = 1; q2[n2++] = v; }
        }
    }
    for (int h = 0; h < n2; ++h) {
        int u = q2[h];
        int up = cf.up_id[u];
        if (up >= 0 && !vis[up]) { vis[up] = 1; q2[n2++] = up; }
    }
    if (n0 + n1 + n2 != n) return false;

    cf.valid = true;
    return true;
}

static inline void enforce_support(const CompiledFort& cf, int16_t* hp, uint32_t* vis, uint32_t& stamp, int& standing_count) {
    if (standing_count == 0) return;
    uint32_t st = ++stamp;
    int q0[1024], q1[1024], q2[1024];
    int n0 = 0, n1 = 0, n2 = 0;
    const int n = cf.n;
    for (int i = 0; i < n; ++i) {
        if (hp[i] > 0 && cf.is_root[i]) {
            vis[i] = st;
            q0[n0++] = i;
        }
    }
    for (int h = 0; h < n0; ++h) {
        int u = q0[h];
        int up = cf.up_id[u];
        if (up >= 0 && hp[up] > 0 && vis[up] != st) { vis[up] = st; q0[n0++] = up; }
    }
    for (int h = 0; h < n0; ++h) {
        int u = q0[h];
        for (int d = 0; d < 4; ++d) {
            int v = cf.side_id[u][d];
            if (v >= 0 && hp[v] > 0 && vis[v] != st) { vis[v] = st; q1[n1++] = v; }
        }
    }
    for (int h = 0; h < n1; ++h) {
        int u = q1[h];
        int up = cf.up_id[u];
        if (up >= 0 && hp[up] > 0 && vis[up] != st) { vis[up] = st; q1[n1++] = up; }
    }
    for (int h = 0; h < n1; ++h) {
        int u = q1[h];
        for (int d = 0; d < 4; ++d) {
            int v = cf.side_id[u][d];
            if (v >= 0 && hp[v] > 0 && vis[v] != st) { vis[v] = st; q2[n2++] = v; }
        }
    }
    for (int h = 0; h < n2; ++h) {
        int u = q2[h];
        int up = cf.up_id[u];
        if (up >= 0 && hp[up] > 0 && vis[up] != st) { vis[up] = st; q2[n2++] = up; }
    }
    int reached = n0 + n1 + n2;
    if (reached < standing_count) {
        for (int i = 0; i < n; ++i) {
            if (hp[i] > 0 && vis[i] != st) {
                hp[i] = 0;
            }
        }
        standing_count = reached;
    }
}

double evaluate_fort(
    void* ds_ptr,
    int n,
    const int* xs,
    const int* ys,
    const int* zs,
    const int* types,
    int* out_scores // optional: length num_sieges
) {
    auto* ds = static_cast<SiegeDataset*>(ds_ptr);
    CompiledFort cf;
    if (!compile_fort(n, xs, ys, zs, types, cf)) {
        return -1.0;
    }

    int16_t hp[1024];
    uint32_t vis[1024];
    std::memset(vis, 0, sizeof(vis));
    uint32_t stamp = 1;

    const int16_t* paths = ds->paths.data();
    const Shot* shots = ds->shots.data();
    const WaveData* waves = ds->waves.data();

    long long total_survived = 0;

    for (int s = 0; s < ds->num_sieges; ++s) {
        std::memcpy(hp, cf.bstr, n * sizeof(int16_t));
        int standing_count = n;
        int coins = 1000 - cf.initial_cost;
        int core_hp = 100;
        int survived = 0;

        for (int w = 0; w < 40; ++w) {
            const WaveData& wd = waves[s * 40 + w];
            for (int si = 0; si < wd.shot_len; ++si) {
                const Shot& sh = shots[wd.shot_offset + si];
                const int16_t* p = paths + sh.path_offset;
                int plen = sh.path_len;

                if (sh.type == SHOT_FIRE) {
                    for (int k = 0; k < plen; ++k) {
                        int16_t cell = p[k];
                        if (cell == -1) break; // core stops fire pot, nothing happens
                        int bid = cf.cell_to_id[cell];
                        if (bid >= 0 && hp[bid] > 0) {
                            if (cf.btype[bid] == 1) {
                                // BFS burn up to 8 wood blocks
                                int fq[8];
                                int fcnt = 0;
                                hp[bid] = 0;
                                --standing_count;
                                fq[fcnt++] = bid;
                                for (int fh = 0; fh < fcnt && fcnt < 8; ++fh) {
                                    int u = fq[fh];
                                    for (int d = 0; d < 6; ++d) {
                                        int v = cf.fire_nb[u][d];
                                        if (v >= 0 && hp[v] > 0) {
                                            hp[v] = 0;
                                            --standing_count;
                                            fq[fcnt++] = v;
                                            if (fcnt == 8) break;
                                        }
                                    }
                                }
                                enforce_support(cf, hp, vis, stamp, standing_count);
                            }
                            break; // fire pot stops at first standing block
                        }
                    }
                } else {
                    // Boulder or Ram
                    int dmg = sh.dmg;
                    for (int k = 0; k < plen; ++k) {
                        int16_t cell = p[k];
                        if (cell == -1) {
                            core_hp -= dmg;
                            break;
                        }
                        int bid = cf.cell_to_id[cell];
                        if (bid >= 0 && hp[bid] > 0) {
                            if (hp[bid] > dmg) {
                                hp[bid] -= (int16_t)dmg;
                                break;
                            } else {
                                dmg -= hp[bid];
                                hp[bid] = 0;
                                --standing_count;
                                // Only need support check if bid could support a standing neighbor
                                bool need_chk = (cf.up_id[bid] >= 0 && hp[cf.up_id[bid]] > 0);
                                if (!need_chk) {
                                    for (int d = 0; d < 4; ++d) {
                                        int nb = cf.side_id[bid][d];
                                        if (nb >= 0 && hp[nb] > 0 && !cf.is_root[nb]) {
                                            need_chk = true;
                                            break;
                                        }
                                    }
                                }
                                if (need_chk) {
                                    enforce_support(cf, hp, vis, stamp, standing_count);
                                }
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) break;
                }
            }

            if (core_hp <= 0) break;
            ++survived;

            // Repairs after wave (if w < 39 and coins > 0)
            if (w < 39 && coins > 0 && standing_count < n) {
                for (int i = 0; i < n; ++i) {
                    if (hp[i] == 0 && coins >= cf.bcost[i]) {
                        int bel = cf.below_id[i];
                        if (bel == -2 || (bel >= 0 && hp[bel] > 0)) {
                            hp[i] = cf.bstr[i];
                            coins -= cf.bcost[i];
                            ++standing_count;
                            if (coins == 0) break;
                        }
                    }
                }
            }
        }

        if (out_scores) out_scores[s] = survived;
        total_survived += survived;
    }

    return (double)total_survived / ds->num_sieges;
}

} // extern "C"
