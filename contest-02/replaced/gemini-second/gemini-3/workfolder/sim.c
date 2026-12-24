// Self-contained freestanding C (no system headers needed)
typedef unsigned long long u64;
typedef unsigned char u8;
typedef unsigned int u32;

#define sqrt  __builtin_sqrt
#define log   __builtin_log
#define floor __builtin_floor
#define fabs  __builtin_fabs
#define memset __builtin_memset

// Block types
#define EMPTY 0
#define WOOD  1
#define STONE 2
#define IRON  3

static const int BLOCK_COST[4] = {0, 1, 3, 14};
static const int BLOCK_HP[4]   = {0, 30, 80, 240};

typedef struct {
    int x, y, z, type;
} BlockSpec;

typedef struct {
    u64 s[2];
    int has_spare;
    double spare;
} RNG;

static inline u64 rotl(const u64 x, int k) {
    return (x << k) | (x >> (64 - k));
}

static inline u64 rng_next(RNG *r) {
    const u64 s0 = r->s[0];
    u64 s1 = r->s[1];
    const u64 result = s0 + s1;
    s1 ^= s0;
    r->s[0] = rotl(s0, 24) ^ s1 ^ (s1 << 16);
    r->s[1] = rotl(s1, 37);
    return result;
}

static void rng_seed(RNG *r, u64 seed) {
    for (int i = 0; i < 2; i++) {
        seed += 0x9e3779b97f4a7c15ULL;
        u64 z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        r->s[i] = z ^ (z >> 31);
    }
    r->has_spare = 0;
    r->spare = 0.0;
}

static inline double rng_uniform(RNG *r) {
    return (rng_next(r) >> 11) * 0x1.0p-53;
}

static inline double rng_range(RNG *r, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform(r);
}

static double rng_normal(RNG *r, double sd) {
    if (r->has_spare) {
        r->has_spare = 0;
        return r->spare * sd;
    }
    double u, v, s;
    do {
        u = 2.0 * rng_uniform(r) - 1.0;
        v = 2.0 * rng_uniform(r) - 1.0;
        s = u * u + v * v;
    } while (s >= 1.0 || s == 0.0);
    s = sqrt(-2.0 * log(s) / s);
    r->spare = v * s;
    r->has_spare = 1;
    return u * s * sd;
}

static inline int idx(int x, int y, int z) {
    return (z * 24 + y) * 24 + x;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline int is_on_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 2);
}

static void zero_ints(int *p, int n) {
    for (int i = 0; i < n; i++) p[i] = 0;
}

static void zero_u8(u8 *p, int n, u8 val) {
    for (int i = 0; i < n; i++) p[i] = val;
}

static void zero_doubles(double *p, int n) {
    for (int i = 0; i < n; i++) p[i] = 0.0;
}

static int check_support(int *hp, u8 *btype, int *active_list, int *active_cnt) {
    u8 dist[5760];
    zero_u8(dist, 5760, 99);

    int q0[5760], q1[5760], q2[5760];
    int n0 = 0, n1 = 0, n2 = 0;

    int cnt = *active_cnt;
    for (int i = 0; i < cnt; i++) {
        int id = active_list[i];
        if (hp[id] <= 0) continue;
        int z = id / 576;
        int rem = id % 576;
        int y = rem / 24;
        int x = rem % 24;
        if (z == 0 || is_on_core(x, y, z)) {
            dist[id] = 0;
            q0[n0++] = id;
        }
    }

    int *qs[3] = {q0, q1, q2};
    int *ns[3] = {&n0, &n1, &n2};
    static const int dx[4] = {1, -1, 0, 0};
    static const int dy[4] = {0, 0, 1, -1};

    for (int d = 0; d <= 2; d++) {
        int *q = qs[d];
        int *nq = ns[d];
        for (int head = 0; head < *nq; head++) {
            int id = q[head];
            if (dist[id] < d) continue;
            int z = id / 576;
            int rem = id % 576;
            int y = rem / 24;
            int x = rem % 24;

            if (z + 1 < 10) {
                int uid = id + 576;
                if (hp[uid] > 0 && dist[uid] > d) {
                    dist[uid] = (u8)d;
                    q[(*nq)++] = uid;
                }
            }
            if (d < 2) {
                int *qnext = qs[d + 1];
                int *nqnext = ns[d + 1];
                for (int k = 0; k < 4; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    if ((u32)nx < 24u && (u32)ny < 24u) {
                        int nid = (z * 24 + ny) * 24 + nx;
                        if (hp[nid] > 0 && dist[nid] > d + 1) {
                            dist[nid] = (u8)(d + 1);
                            qnext[(*nqnext)++] = nid;
                        }
                    }
                }
            }
        }
    }

    int dropped = 0;
    int new_cnt = 0;
    for (int i = 0; i < cnt; i++) {
        int id = active_list[i];
        if (hp[id] <= 0) continue;
        if (dist[id] > 2) {
            hp[id] = 0;
            btype[id] = EMPTY;
            dropped++;
        } else {
            active_list[new_cnt++] = id;
        }
    }
    *active_cnt = new_cnt;
    return dropped;
}

int validate_fort(const BlockSpec *blocks, int n_blocks, int *out_cost) {
    int hp[5760];
    u8 btype[5760];
    int active[5760];
    zero_ints(hp, 5760);
    zero_u8(btype, 5760, 0);

    int cost = 0;
    for (int i = 0; i < n_blocks; i++) {
        int x = blocks[i].x;
        int y = blocks[i].y;
        int z = blocks[i].z;
        int t = blocks[i].type;
        if (x < 0 || x >= 24 || y < 0 || y >= 24 || z < 0 || z >= 10) return 1;
        if (is_core(x, y, z)) return 2;
        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) return 3;
        if (t < 1 || t > 3) return 5;
        int id = idx(x, y, z);
        if (hp[id] > 0) return 4;
        hp[id] = BLOCK_HP[t];
        btype[id] = (u8)t;
        active[i] = id;
        cost += BLOCK_COST[t];
    }
    if (out_cost) *out_cost = cost;
    if (cost > 1000) return 6;

    int ac = n_blocks;
    int dropped = check_support(hp, btype, active, &ac);
    if (dropped > 0) return 7;
    return 0;
}

static void draw_edge_point(RNG *r, double *x0, double *y0) {
    int edge = (int)(rng_next(r) >> 62);
    double pos = rng_range(r, 0.5, 23.5);
    switch (edge) {
        case 0: *x0 = 0.0;  *y0 = pos;  break;
        case 1: *x0 = 24.0; *y0 = pos;  break;
        case 2: *x0 = pos;  *y0 = 0.0;  break;
        default:*x0 = pos;  *y0 = 24.0; break;
    }
}

static int trace_parabola(double x0, double y0, double x1, double y1, double h_mid, int *cell_ids) {
    double dx = x1 - x0;
    double dy = y1 - y0;
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;

    double disc = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc)) / (2.0 * a);

    double ts[96];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - x0) / dx;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - y0) / dy;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= 10; k++) {
        double ck = c - (double)k;
        double d = b * b - 4.0 * a * ck;
        if (d > 0.0) {
            double sd = sqrt(d);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }

    for (int i = 1; i < nt; i++) {
        double v = ts[i];
        int j = i - 1;
        while (j >= 0 && ts[j] > v) {
            ts[j + 1] = ts[j];
            j--;
        }
        ts[j + 1] = v;
    }

    int n_cells = 0;
    int prev_id = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int cx = (int)floor(x0 + tm * dx);
        int cy = (int)floor(y0 + tm * dy);
        int cz = (int)floor((a * tm + b) * tm + c);
        if ((u32)cx < 24u && (u32)cy < 24u && (u32)cz < 10u) {
            int id = idx(cx, cy, cz);
            if (id != prev_id) {
                cell_ids[n_cells++] = id;
                prev_id = id;
            }
        }
    }
    return n_cells;
}

static int trace_ram(double x0, double y0, double x1, double y1, int *cell_ids) {
    double dx = x1 - x0;
    double dy = y1 - y0;
    double ts[56];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - x0) / dx;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - y0) / dy;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }

    for (int i = 1; i < nt; i++) {
        double v = ts[i];
        int j = i - 1;
        while (j >= 0 && ts[j] > v) {
            ts[j + 1] = ts[j];
            j--;
        }
        ts[j + 1] = v;
    }

    int n_cells = 0;
    int prev_id = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int cx = (int)floor(x0 + tm * dx);
        int cy = (int)floor(y0 + tm * dy);
        if ((u32)cx < 24u && (u32)cy < 24u) {
            int id = idx(cx, cy, 0);
            if (id != prev_id) {
                cell_ids[n_cells++] = id;
                prev_id = id;
            }
        }
    }
    return n_cells;
}

typedef struct {
    int kind;
    double x0, y0, x1, y1, h_mid;
} AerialShot;

typedef struct {
    double x0, y0, x1, y1;
} RamShot;

typedef struct {
    double mean_score;
    double std_err;
    double mean_boulder_core_dmg;
    double mean_ram_core_dmg;
    double mean_coins_left;
    double mean_collapsed_blocks;
    double mean_burned_blocks;
} SimStats;

void simulate_many(
    const BlockSpec *blocks,
    int n_blocks,
    int n_sieges,
    u64 base_seed,
    int *out_scores,
    SimStats *out_stats
) {
    int init_cost = 0;
    for (int i = 0; i < n_blocks; i++) {
        init_cost += BLOCK_COST[blocks[i].type];
    }

    int hp[5760];
    u8 btype[5760];
    int active[5760];
    int path[128];

    static const int fdx[6] = {0, 1, -1, 0,  0,  0};
    static const int fdy[6] = {0, 0,  0, 1, -1,  0};
    static const int fdz[6] = {1, 0,  0, 0,  0, -1};

    double sum_score = 0.0, sum_sq_score = 0.0;
    double sum_b_core = 0.0, sum_r_core = 0.0;
    double sum_coins = 0.0, sum_collapsed = 0.0, sum_burned = 0.0;

    for (int s = 0; s < n_sieges; s++) {
        RNG rng;
        rng_seed(&rng, base_seed + (u64)s * 1000003ULL);

        zero_ints(hp, 5760);
        zero_u8(btype, 5760, 0);
        int active_cnt = 0;
        for (int i = 0; i < n_blocks; i++) {
            int id = idx(blocks[i].x, blocks[i].y, blocks[i].z);
            int t = blocks[i].type;
            hp[id] = BLOCK_HP[t];
            btype[id] = (u8)t;
            active[active_cnt++] = id;
        }

        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        int b_core_dmg = 0, r_core_dmg = 0;
        int collapsed_tot = 0, burned_tot = 0;

        for (int wave = 1; wave <= 40; wave++) {
            int nb = 4 + wave;
            int nf = (wave % 2 == 0) ? wave : 0;
            int nr = (wave % 3 == 0) ? 2 : 0;
            int na = nb + nf;

            AerialShot aerial[96];
            for (int i = 0; i < nb; i++) {
                aerial[i].kind = 0;
                draw_edge_point(&rng, &aerial[i].x0, &aerial[i].y0);
                aerial[i].x1 = 12.0 + rng_normal(&rng, 1.6);
                aerial[i].y1 = 12.0 + rng_normal(&rng, 1.6);
                aerial[i].h_mid = rng_range(&rng, 3.0, 9.0);
            }
            for (int i = 0; i < nf; i++) {
                int k = nb + i;
                aerial[k].kind = 1;
                draw_edge_point(&rng, &aerial[k].x0, &aerial[k].y0);
                aerial[k].x1 = 12.0 + rng_normal(&rng, 2.4);
                aerial[k].y1 = 12.0 + rng_normal(&rng, 2.4);
                aerial[k].h_mid = rng_range(&rng, 3.0, 9.0);
            }
            for (int i = na - 1; i > 0; i--) {
                int j = (int)(rng_uniform(&rng) * (double)(i + 1));
                if (j > i) j = i;
                AerialShot tmp = aerial[i];
                aerial[i] = aerial[j];
                aerial[j] = tmp;
            }

            RamShot rams[2];
            for (int i = 0; i < nr; i++) {
                draw_edge_point(&rng, &rams[i].x0, &rams[i].y0);
                rams[i].x1 = rng_range(&rng, 11.1, 12.9);
                rams[i].y1 = rng_range(&rng, 11.1, 12.9);
            }

            int boulder_dmg_init = 60 + 6 * wave;
            for (int i = 0; i < na && core_hp > 0; i++) {
                int nc = trace_parabola(
                    aerial[i].x0, aerial[i].y0,
                    aerial[i].x1, aerial[i].y1,
                    aerial[i].h_mid, path
                );
                if (aerial[i].kind == 0) {
                    int dmg = boulder_dmg_init;
                    for (int p = 0; p < nc && dmg > 0; p++) {
                        int id = path[p];
                        int z = id / 576;
                        int rem = id % 576;
                        int y = rem / 24;
                        int x = rem % 24;
                        if (is_core(x, y, z)) {
                            core_hp -= dmg;
                            b_core_dmg += dmg;
                            dmg = 0;
                            break;
                        }
                        if (hp[id] > 0) {
                            if (hp[id] > dmg) {
                                hp[id] -= dmg;
                                dmg = 0;
                            } else {
                                dmg -= hp[id];
                                hp[id] = 0;
                                btype[id] = EMPTY;
                                collapsed_tot += check_support(hp, btype, active, &active_cnt);
                            }
                        }
                    }
                } else {
                    for (int p = 0; p < nc; p++) {
                        int id = path[p];
                        int z = id / 576;
                        int rem = id % 576;
                        int y = rem / 24;
                        int x = rem % 24;
                        if (is_core(x, y, z)) break;
                        if (hp[id] > 0) {
                            if (btype[id] == WOOD) {
                                int fq[8];
                                int burned = 0;
                                hp[id] = 0;
                                btype[id] = EMPTY;
                                fq[burned++] = id;
                                for (int fh = 0; fh < burned && burned < 8; fh++) {
                                    int uid = fq[fh];
                                    int uz = uid / 576;
                                    int urem = uid % 576;
                                    int uy = urem / 24;
                                    int ux = urem % 24;
                                    for (int dir = 0; dir < 6; dir++) {
                                        int nx = ux + fdx[dir];
                                        int ny = uy + fdy[dir];
                                        int nz = uz + fdz[dir];
                                        if ((u32)nx < 24u && (u32)ny < 24u && (u32)nz < 10u) {
                                            int nid = idx(nx, ny, nz);
                                            if (hp[nid] > 0 && btype[nid] == WOOD) {
                                                hp[nid] = 0;
                                                btype[nid] = EMPTY;
                                                fq[burned++] = nid;
                                                if (burned == 8) break;
                                            }
                                        }
                                    }
                                }
                                burned_tot += burned;
                                collapsed_tot += check_support(hp, btype, active, &active_cnt);
                            }
                            break;
                        }
                    }
                }
            }

            int ram_dmg_init = 200 + 20 * wave;
            for (int i = 0; i < nr && core_hp > 0; i++) {
                int nc = trace_ram(rams[i].x0, rams[i].x0 == rams[i].x0 ? rams[i].y0 : 0.0, rams[i].x1, rams[i].y1, path);
                int dmg = ram_dmg_init;
                for (int p = 0; p < nc && dmg > 0; p++) {
                    int id = path[p];
                    int rem = id % 576;
                    int y = rem / 24;
                    int x = rem % 24;
                    if (is_core(x, y, 0)) {
                        core_hp -= dmg;
                        r_core_dmg += dmg;
                        dmg = 0;
                        break;
                    }
                    if (hp[id] > 0) {
                        if (hp[id] > dmg) {
                            hp[id] -= dmg;
                            dmg = 0;
                        } else {
                            dmg -= hp[id];
                            hp[id] = 0;
                            btype[id] = EMPTY;
                            collapsed_tot += check_support(hp, btype, active, &active_cnt);
                        }
                    }
                }
            }

            if (core_hp <= 0) break;
            survived = wave;

            if (wave < 40 && coins > 0) {
                for (int i = 0; i < n_blocks; i++) {
                    int x = blocks[i].x;
                    int y = blocks[i].y;
                    int z = blocks[i].z;
                    int id = idx(x, y, z);
                    if (hp[id] > 0) continue;
                    int t = blocks[i].type;
                    int c = BLOCK_COST[t];
                    if (coins < c) continue;
                    int supported_below = (z == 0) || is_on_core(x, y, z) || (hp[id - 576] > 0);
                    if (supported_below) {
                        coins -= c;
                        hp[id] = BLOCK_HP[t];
                        btype[id] = (u8)t;
                        active[active_cnt++] = id;
                    }
                }
            }
        }

        if (out_scores) out_scores[s] = survived;
        sum_score += survived;
        sum_sq_score += (double)survived * (double)survived;
        sum_b_core += b_core_dmg;
        sum_r_core += r_core_dmg;
        sum_coins += coins;
        sum_collapsed += collapsed_tot;
        sum_burned += burned_tot;
    }

    if (out_stats) {
        double mean = sum_score / n_sieges;
        double var = (sum_sq_score / n_sieges) - mean * mean;
        if (var < 0.0) var = 0.0;
        out_stats->mean_score = mean;
        out_stats->std_err = (n_sieges > 1) ? sqrt(var / (n_sieges - 1)) : 0.0;
        out_stats->mean_boulder_core_dmg = sum_b_core / n_sieges;
        out_stats->mean_ram_core_dmg = sum_r_core / n_sieges;
        out_stats->mean_coins_left = sum_coins / n_sieges;
        out_stats->mean_collapsed_blocks = sum_collapsed / n_sieges;
        out_stats->mean_burned_blocks = sum_burned / n_sieges;
    }
}

void compute_threat_heatmap(
    int n_waves_sample,
    u64 seed,
    double *boulder_core_dmg_map,
    double *boulder_waste_dmg_map,
    double *ram_core_dmg_map,
    double *fire_hit_map
) {
    zero_doubles(boulder_core_dmg_map, 5760);
    zero_doubles(boulder_waste_dmg_map, 5760);
    zero_doubles(ram_core_dmg_map, 5760);
    zero_doubles(fire_hit_map, 5760);

    RNG rng;
    rng_seed(&rng, seed);
    int path[128];

    for (int s = 0; s < n_waves_sample; s++) {
        for (int wave = 1; wave <= 25; wave++) {
            int nb = 4 + wave;
            int bdmg = 60 + 6 * wave;
            for (int i = 0; i < nb; i++) {
                double x0, y0;
                draw_edge_point(&rng, &x0, &y0);
                double x1 = 12.0 + rng_normal(&rng, 1.6);
                double y1 = 12.0 + rng_normal(&rng, 1.6);
                double h_mid = rng_range(&rng, 3.0, 9.0);
                int nc = trace_parabola(x0, y0, x1, y1, h_mid, path);
                int core_idx = -1;
                for (int p = 0; p < nc; p++) {
                    int id = path[p];
                    int z = id / 576;
                    int rem = id % 576;
                    if (is_core(rem % 24, rem / 24, z)) {
                        core_idx = p;
                        break;
                    }
                }
                if (core_idx >= 0) {
                    for (int p = 0; p < core_idx; p++) {
                        boulder_core_dmg_map[path[p]] += bdmg;
                    }
                } else {
                    for (int p = 0; p < nc; p++) {
                        boulder_waste_dmg_map[path[p]] += bdmg;
                    }
                }
            }
            if (wave % 2 == 0) {
                for (int i = 0; i < wave; i++) {
                    double x0, y0;
                    draw_edge_point(&rng, &x0, &y0);
                    double x1 = 12.0 + rng_normal(&rng, 2.4);
                    double y1 = 12.0 + rng_normal(&rng, 2.4);
                    double h_mid = rng_range(&rng, 3.0, 9.0);
                    int nc = trace_parabola(x0, y0, x1, y1, h_mid, path);
                    for (int p = 0; p < nc; p++) {
                        fire_hit_map[path[p]] += 1.0;
                    }
                }
            }
            if (wave % 3 == 0) {
                int rdmg = 200 + 20 * wave;
                for (int i = 0; i < 2; i++) {
                    double x0, y0;
                    draw_edge_point(&rng, &x0, &y0);
                    double x1 = rng_range(&rng, 11.1, 12.9);
                    double y1 = rng_range(&rng, 11.1, 12.9);
                    int nc = trace_ram(x0, y0, x1, y1, path);
                    for (int p = 0; p < nc; p++) {
                        int id = path[p];
                        int rem = id % 576;
                        if (is_core(rem % 24, rem / 24, 0)) break;
                        ram_core_dmg_map[id] += rdmg;
                    }
                }
            }
        }
    }
}
