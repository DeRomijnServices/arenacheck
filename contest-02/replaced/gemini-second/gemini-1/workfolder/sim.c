#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define GX 24
#define GY 24
#define GZ 10
#define NCELLS (GX * GY * GZ)
#define CORE_SENTINEL 65535
#define MAX_BLOCKS 1005
#define MAX_PATH 96
#define MAX_WAVES 40
#define MAX_SHOTS_PER_WAVE 90

static inline int cell_idx(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

static inline int is_core(int x, int y, int z) {
    return (x >= 11 && x <= 12 && y >= 11 && y <= 12 && z >= 0 && z <= 1);
}

// Fast deterministic RNG (xoshiro256**)
typedef struct {
    uint64_t s[4];
} rng_t;

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static uint64_t rng_next(rng_t *r) {
    const uint64_t result = rotl(r->s[1] * 5, 7) * 9;
    const uint64_t t = r->s[1] << 17;
    r->s[2] ^= r->s[0];
    r->s[3] ^= r->s[1];
    r->s[1] ^= r->s[2];
    r->s[0] ^= r->s[3];
    r->s[2] ^= t;
    r->s[3] = rotl(r->s[3], 45);
    return result;
}

static void rng_seed(rng_t *r, uint64_t seed) {
    for (int i = 0; i < 4; i++) {
        seed += 0x9e3779b97f4a7c15ULL;
        uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        r->s[i] = z ^ (z >> 31);
    }
}

static inline double rng_uniform(rng_t *r) {
    return (rng_next(r) >> 11) * 0x1.0p-53;
}

static inline double rng_range(rng_t *r, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform(r);
}

static double rng_normal(rng_t *r, double sigma) {
    double u1 = rng_uniform(r);
    if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_uniform(r);
    return sigma * sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);
}

// Shot types: 0 = boulder, 1 = firepot, 2 = ram
typedef struct {
    uint8_t type;
    uint8_t len;
    uint16_t dmg;
    uint16_t path[MAX_PATH];
} shot_t;

typedef struct {
    uint8_t nshots;
    shot_t shots[MAX_SHOTS_PER_WAVE];
} wave_t;

typedef struct {
    wave_t waves[MAX_WAVES];
} siege_t;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static void random_edge_point(rng_t *r, double *x0, double *y0) {
    int edge = (int)(rng_next(r) & 3ULL);
    double u = rng_range(r, 0.5, 23.5);
    if (edge == 0) { *x0 = 0.0;  *y0 = u; }
    else if (edge == 1) { *x0 = 24.0; *y0 = u; }
    else if (edge == 2) { *x0 = u; *y0 = 0.0; }
    else { *x0 = u; *y0 = 24.0; }
}

static void build_arc_path(shot_t *sh, double x0, double y0, double xt, double yt, double h_mid) {
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    // t_end > 0 where a*t^2 + b*t + 0.5 = 0 (a < 0)
    double disc0 = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc0)) / (2.0 * a);

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    double dx = xt - x0;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - x0) / dx;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    double dy = yt - y0;
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - y0) / dy;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= 10; k++) {
        double ck = c - (double)k;
        double disc = b * b - 4.0 * a * ck;
        if (disc > 0.0) {
            double sq = sqrt(disc);
            double t1 = (-b + sq) / (2.0 * a);
            double t2 = (-b - sq) / (2.0 * a);
            if (t1 > 0.0 && t1 < t_end) ts[nt++] = t1;
            if (t2 > 0.0 && t2 < t_end) ts[nt++] = t2;
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int plen = 0;
    int prev = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] <= 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + tm * dx;
        double ym = y0 + tm * dy;
        double zm = (a * tm + b) * tm + c;
        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        int iz = (int)floor(zm);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY || iz < 0 || iz >= GZ) continue;
        if (is_core(ix, iy, iz)) {
            if (plen < MAX_PATH) sh->path[plen++] = CORE_SENTINEL;
            break;
        }
        int idx = cell_idx(ix, iy, iz);
        if (idx != prev) {
            if (plen < MAX_PATH) sh->path[plen++] = (uint16_t)idx;
            prev = idx;
        }
    }
    sh->len = (uint8_t)plen;
}

static void build_ram_path(shot_t *sh, double x0, double y0, double xt, double yt) {
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    double dx = xt - x0;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - x0) / dx;
            if (t > 0.0 && t < 1.0) ts[nt++] = t;
        }
    }
    double dy = yt - y0;
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - y0) / dy;
            if (t > 0.0 && t < 1.0) ts[nt++] = t;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);

    int plen = 0;
    int prev = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] <= 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)floor(x0 + tm * dx);
        int iy = (int)floor(y0 + tm * dy);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) continue;
        if (is_core(ix, iy, 0)) {
            if (plen < MAX_PATH) sh->path[plen++] = CORE_SENTINEL;
            break;
        }
        int idx = cell_idx(ix, iy, 0);
        if (idx != prev) {
            if (plen < MAX_PATH) sh->path[plen++] = (uint16_t)idx;
            prev = idx;
        }
    }
    sh->len = (uint8_t)plen;
}

static siege_t *g_sieges = NULL;
static int g_num_sieges = 0;

void init_sieges(int num_sieges, uint64_t seed) {
    if (g_sieges) free(g_sieges);
    g_sieges = (siege_t *)malloc((size_t)num_sieges * sizeof(siege_t));
    g_num_sieges = num_sieges;
    rng_t rng;
    rng_seed(&rng, seed);

    for (int s = 0; s < num_sieges; s++) {
        siege_t *sg = &g_sieges[s];
        for (int w = 1; w <= MAX_WAVES; w++) {
            wave_t *wv = &sg->waves[w - 1];
            int nb = 4 + w;
            int nf = (w % 2 == 0) ? w : 0;
            int nr = (w % 3 == 0) ? 2 : 0;
            int n_arc = nb + nf;

            for (int i = 0; i < nb; i++) {
                shot_t *sh = &wv->shots[i];
                sh->type = 0;
                sh->dmg = (uint16_t)(60 + 6 * w);
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double xt = 12.0 + rng_normal(&rng, 1.6);
                double yt = 12.0 + rng_normal(&rng, 1.6);
                double hm = rng_range(&rng, 3.0, 9.0);
                build_arc_path(sh, x0, y0, xt, yt, hm);
            }
            for (int i = 0; i < nf; i++) {
                shot_t *sh = &wv->shots[nb + i];
                sh->type = 1;
                sh->dmg = 0;
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double xt = 12.0 + rng_normal(&rng, 2.4);
                double yt = 12.0 + rng_normal(&rng, 2.4);
                double hm = rng_range(&rng, 3.0, 9.0);
                build_arc_path(sh, x0, y0, xt, yt, hm);
            }
            // Shuffle boulders and fire pots
            for (int i = n_arc - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                if (j != i) {
                    shot_t tmp = wv->shots[i];
                    wv->shots[i] = wv->shots[j];
                    wv->shots[j] = tmp;
                }
            }
            for (int i = 0; i < nr; i++) {
                shot_t *sh = &wv->shots[n_arc + i];
                sh->type = 2;
                sh->dmg = (uint16_t)(200 + 20 * w);
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double xt = rng_range(&rng, 11.1, 12.9);
                double yt = rng_range(&rng, 11.1, 12.9);
                build_ram_path(sh, x0, y0, xt, yt);
            }
            wv->nshots = (uint8_t)(n_arc + nr);
        }
    }
}

// Block types: 1 = wood (cost 1, hp 30), 2 = stone (cost 3, hp 80), 3 = iron (cost 14, hp 240)
static const int TYPE_COST[4] = {0, 1, 3, 14};
static const int TYPE_HP[4]   = {0, 30, 80, 240};

typedef struct {
    int n;
    int total_cost;
    int16_t cell_to_idx[NCELLS];
    uint8_t btype[MAX_BLOCKS];
    uint8_t cost[MAX_BLOCKS];
    int16_t max_hp[MAX_BLOCKS];
    uint8_t is_root[MAX_BLOCKS];     // z==0 or (z==2 && x in 11..12 && y in 11..12)
    int16_t below_idx[MAX_BLOCKS];   // -2 if ground or core below, -1 if empty cell below, >=0 if block index below
    int16_t up_idx[MAX_BLOCKS];
    int16_t side_idx[MAX_BLOCKS][4]; // +x, -x, +y, -y
    int16_t fire_nbr[MAX_BLOCKS][6]; // up, +x, -x, +y, -y, down
} fort_compiled_t;

// Returns 0 if valid, >0 error code otherwise
int compile_fort(int n, const int *xs, const int *ys, const int *zs, const int *types, fort_compiled_t *fc) {
    if (n < 0 || n > MAX_BLOCKS) return 1;
    fc->n = n;
    for (int c = 0; c < NCELLS; c++) fc->cell_to_idx[c] = -1;

    int total_cost = 0;
    for (int i = 0; i < n; i++) {
        int x = xs[i], y = ys[i], z = zs[i], t = types[i];
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return 2;
        if (t < 1 || t > 3) return 3;
        if (is_core(x, y, z)) return 4;
        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) return 5;
        int c = cell_idx(x, y, z);
        if (fc->cell_to_idx[c] != -1) return 6;
        fc->cell_to_idx[c] = (int16_t)i;
        fc->btype[i] = (uint8_t)t;
        fc->cost[i] = (uint8_t)TYPE_COST[t];
        fc->max_hp[i] = (int16_t)TYPE_HP[t];
        total_cost += TYPE_COST[t];
    }
    if (total_cost > 1000) return 7;
    fc->total_cost = total_cost;

    const int dx4[4] = {1, -1, 0, 0};
    const int dy4[4] = {0, 0, 1, -1};
    // Fire order: up, +x, -x, +y, -y, down
    const int fdx[6] = {0, 1, -1, 0, 0, 0};
    const int fdy[6] = {0, 0, 0, 1, -1, 0};
    const int fdz[6] = {1, 0, 0, 0, 0, -1};

    for (int i = 0; i < n; i++) {
        int x = xs[i], y = ys[i], z = zs[i];
        int on_ground = (z == 0);
        int on_core = (z == 2 && x >= 11 && x <= 12 && y >= 11 && y <= 12);
        fc->is_root[i] = (uint8_t)(on_ground || on_core);

        if (on_ground || on_core) {
            fc->below_idx[i] = -2;
        } else {
            fc->below_idx[i] = fc->cell_to_idx[cell_idx(x, y, z - 1)];
        }

        fc->up_idx[i] = (z + 1 < GZ) ? fc->cell_to_idx[cell_idx(x, y, z + 1)] : -1;

        for (int k = 0; k < 4; k++) {
            int nx = x + dx4[k], ny = y + dy4[k];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY)
                fc->side_idx[i][k] = fc->cell_to_idx[cell_idx(nx, ny, z)];
            else
                fc->side_idx[i][k] = -1;
        }
        for (int k = 0; k < 6; k++) {
            int nx = x + fdx[k], ny = y + fdy[k], nz = z + fdz[k];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ)
                fc->fire_nbr[i][k] = fc->cell_to_idx[cell_idx(nx, ny, nz)];
            else
                fc->fire_nbr[i][k] = -1;
        }
    }

    // Check initial support via 3-bucket 0-1 BFS
    uint8_t vis[MAX_BLOCKS];
    memset(vis, 0, (size_t)n);
    int16_t q[3][MAX_BLOCKS];
    int qlen[3] = {0, 0, 0};

    for (int i = 0; i < n; i++) {
        if (fc->is_root[i] && !vis[i]) {
            int cur = i;
            while (cur != -1 && !vis[cur]) {
                vis[cur] = 1;
                q[0][qlen[0]++] = (int16_t)cur;
                cur = fc->up_idx[cur];
            }
        }
    }
    for (int d = 0; d < 2; d++) {
        for (int qi = 0; qi < qlen[d]; qi++) {
            int u = q[d][qi];
            for (int k = 0; k < 4; k++) {
                int v = fc->side_idx[u][k];
                while (v != -1 && !vis[v]) {
                    vis[v] = 1;
                    q[d + 1][qlen[d + 1]++] = (int16_t)v;
                    v = fc->up_idx[v];
                }
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (!vis[i]) return 8; // unsupported block
    }
    return 0;
}

static inline void check_support_runtime(const fort_compiled_t *fc, int16_t *hp, uint32_t *vis, uint32_t *pstamp) {
    uint32_t st = ++(*pstamp);
    int n = fc->n;
    int16_t q0[MAX_BLOCKS], q1[MAX_BLOCKS];
    int len0 = 0, len1 = 0;

    for (int i = 0; i < n; i++) {
        if (fc->is_root[i] && hp[i] > 0 && vis[i] != st) {
            int cur = i;
            while (cur != -1 && hp[cur] > 0 && vis[cur] != st) {
                vis[cur] = st;
                q0[len0++] = (int16_t)cur;
                cur = fc->up_idx[cur];
            }
        }
    }
    for (int qi = 0; qi < len0; qi++) {
        int u = q0[qi];
        for (int k = 0; k < 4; k++) {
            int v = fc->side_idx[u][k];
            while (v != -1 && hp[v] > 0 && vis[v] != st) {
                vis[v] = st;
                q1[len1++] = (int16_t)v;
                v = fc->up_idx[v];
            }
        }
    }
    for (int qi = 0; qi < len1; qi++) {
        int u = q1[qi];
        for (int k = 0; k < 4; k++) {
            int v = fc->side_idx[u][k];
            while (v != -1 && hp[v] > 0 && vis[v] != st) {
                vis[v] = st;
                v = fc->up_idx[v];
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (hp[i] > 0 && vis[i] != st) {
            hp[i] = 0;
        }
    }
}

static int run_one_siege(const fort_compiled_t *fc, const siege_t *sg) {
    int n = fc->n;
    int16_t hp[MAX_BLOCKS];
    uint32_t vis[MAX_BLOCKS];
    uint32_t stamp = 1;
    memset(vis, 0, (size_t)n * sizeof(uint32_t));
    memcpy(hp, fc->max_hp, (size_t)n * sizeof(int16_t));

    int core_hp = 100;
    int coins = 1000 - fc->total_cost;

    for (int w = 0; w < MAX_WAVES; w++) {
        const wave_t *wv = &sg->waves[w];
        int nshots = wv->nshots;
        for (int si = 0; si < nshots; si++) {
            const shot_t *sh = &wv->shots[si];
            int plen = sh->len;
            if (sh->type == 0 || sh->type == 2) {
                // Boulder or ram
                int dmg = sh->dmg;
                for (int pi = 0; pi < plen; pi++) {
                    uint16_t c = sh->path[pi];
                    if (c == CORE_SENTINEL) {
                        core_hp -= dmg;
                        break;
                    }
                    int bi = fc->cell_to_idx[c];
                    if (bi >= 0 && hp[bi] > 0) {
                        if (hp[bi] > dmg) {
                            hp[bi] = (int16_t)(hp[bi] - dmg);
                            dmg = 0;
                            break;
                        } else {
                            dmg -= hp[bi];
                            hp[bi] = 0;
                            check_support_runtime(fc, hp, vis, &stamp);
                            if (dmg == 0) break;
                        }
                    }
                }
                if (core_hp <= 0) return w;
            } else {
                // Fire pot
                for (int pi = 0; pi < plen; pi++) {
                    uint16_t c = sh->path[pi];
                    if (c == CORE_SENTINEL) {
                        break;
                    }
                    int bi = fc->cell_to_idx[c];
                    if (bi >= 0 && hp[bi] > 0) {
                        if (fc->btype[bi] == 1) {
                            // Wood: BFS up to 8 connected wood blocks
                            uint32_t fst = ++stamp;
                            int16_t fq[8];
                            int qh = 0, qt = 0;
                            fq[qt++] = (int16_t)bi;
                            vis[bi] = fst;
                            while (qh < qt && qt < 8) {
                                int u = fq[qh++];
                                for (int k = 0; k < 6; k++) {
                                    int v = fc->fire_nbr[u][k];
                                    if (v >= 0 && hp[v] > 0 && fc->btype[v] == 1 && vis[v] != fst) {
                                        vis[v] = fst;
                                        fq[qt++] = (int16_t)v;
                                        if (qt == 8) break;
                                    }
                                }
                            }
                            for (int q = 0; q < qt; q++) {
                                hp[fq[q]] = 0;
                            }
                            check_support_runtime(fc, hp, vis, &stamp);
                        }
                        break; // Fire pot stops at first standing block regardless of type
                    }
                }
            }
        }
        // Wave w survived! Perform repairs in list order
        if (w + 1 < MAX_WAVES && coins > 0) {
            for (int i = 0; i < n; i++) {
                if (hp[i] == 0 && coins >= fc->cost[i]) {
                    int b = fc->below_idx[i];
                    if (b == -2 || (b >= 0 && hp[b] > 0)) {
                        coins -= fc->cost[i];
                        hp[i] = fc->max_hp[i];
                    }
                }
            }
        }
    }
    return MAX_WAVES;
}

double eval_fort(int n, const int *xs, const int *ys, const int *zs, const int *types,
                 int num_eval, int *out_err, int *out_scores) {
    static fort_compiled_t fc;
    int err = compile_fort(n, xs, ys, zs, types, &fc);
    if (out_err) *out_err = err;
    if (err != 0) return -1.0;

    if (num_eval <= 0 || num_eval > g_num_sieges) num_eval = g_num_sieges;
    long total = 0;
    for (int s = 0; s < num_eval; s++) {
        int sc = run_one_siege(&fc, &g_sieges[s]);
        if (out_scores) out_scores[s] = sc;
        total += sc;
    }
    return (double)total / (double)num_eval;
}

// Compute cell hit heatmaps across initialized sieges (up to max_wave)
void compute_hit_heatmap(int num_sieges, int max_wave,
                         int *core_boulder_hits, int *miss_boulder_hits,
                         int *fire_hits, int *ram_hits) {
    memset(core_boulder_hits, 0, NCELLS * sizeof(int));
    memset(miss_boulder_hits, 0, NCELLS * sizeof(int));
    memset(fire_hits, 0, NCELLS * sizeof(int));
    memset(ram_hits, 0, NCELLS * sizeof(int));
    if (num_sieges > g_num_sieges) num_sieges = g_num_sieges;
    if (max_wave > MAX_WAVES) max_wave = MAX_WAVES;
    for (int s = 0; s < num_sieges; s++) {
        const siege_t *sg = &g_sieges[s];
        for (int w = 0; w < max_wave; w++) {
            const wave_t *wv = &sg->waves[w];
            for (int si = 0; si < wv->nshots; si++) {
                const shot_t *sh = &wv->shots[si];
                int hits_core = (sh->len > 0 && sh->path[sh->len - 1] == CORE_SENTINEL);
                int *arr;
                if (sh->type == 0) arr = hits_core ? core_boulder_hits : miss_boulder_hits;
                else if (sh->type == 1) arr = fire_hits;
                else arr = ram_hits;
                for (int pi = 0; pi < sh->len; pi++) {
                    uint16_t c = sh->path[pi];
                    if (c == CORE_SENTINEL) break;
                    arr[c]++;
                }
            }
        }
    }
}

