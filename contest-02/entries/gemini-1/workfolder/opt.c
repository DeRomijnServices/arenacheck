#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <time.h>

#define GX 24
#define GY 24
#define GZ 10
#define NCELLS (GX * GY * GZ)
#define MAX_WAVES 40
#define MAX_PATH 96

#define B_NONE  0
#define B_WOOD  1
#define B_STONE 2
#define B_IRON  3
#define B_CORE  4

static const int B_COST[4] = {0, 1, 3, 14};
static const int B_HP[4]   = {0, 30, 80, 240};

static inline int cell_idx(int x, int y, int z) { return (z * GY + y) * GX + x; }
static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

typedef struct { uint64_t s[4]; } rng_t;
static inline uint64_t rotl(const uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
static inline uint64_t rng_next(rng_t *r) {
    const uint64_t result = rotl(r->s[1] * 5, 7) * 9;
    const uint64_t t = r->s[1] << 17;
    r->s[2] ^= r->s[0]; r->s[3] ^= r->s[1]; r->s[1] ^= r->s[2]; r->s[0] ^= r->s[3];
    r->s[2] ^= t; r->s[3] = rotl(r->s[3], 45);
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
static inline double rng_uniform(rng_t *r) { return (rng_next(r) >> 11) * 0x1.0p-53; }
static inline double rng_range(rng_t *r, double lo, double hi) { return lo + (hi - lo) * rng_uniform(r); }
static double rng_normal(rng_t *r, double mean, double std) {
    double u1 = rng_uniform(r); if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_uniform(r);
    return mean + std * sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);
}

#define SHOT_BOULDER 0
#define SHOT_FIREPOT 1
#define SHOT_RAM     2

typedef struct {
    uint8_t type, len;
    uint16_t dmg;
    uint16_t cells[MAX_PATH];
} shot_t;

#define MAX_WAVE_SHOTS 90
typedef struct {
    int count[MAX_WAVES + 1];
    shot_t shots[MAX_WAVES + 1][MAX_WAVE_SHOTS];
} siege_t;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da > db) - (da < db);
}

static void random_edge_point(rng_t *r, double *x0, double *y0) {
    int edge = (int)(rng_next(r) & 3ULL);
    double p = rng_range(r, 0.5, 23.5);
    if (edge == 0) { *x0 = 0.0; *y0 = p; }
    else if (edge == 1) { *x0 = 24.0; *y0 = p; }
    else if (edge == 2) { *x0 = p; *y0 = 0.0; }
    else { *x0 = p; *y0 = 24.0; }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double zm, shot_t *sh) {
    double vx = xt - x0, vy = yt - y0;
    double a = 3.0 - 4.0 * zm, b = 4.0 * zm - 2.5, c = 0.5;
    double t_end = (-b - sqrt(b * b - 4.0 * a * c)) / (2.0 * a);
    double ts[128]; int nt = 0;
    ts[nt++] = 0.0; ts[nt++] = t_end;
    if (fabs(vx) > 1e-12) for (int k = 0; k <= GX; k++) { double t = (k - x0) / vx; if (t > 1e-11 && t < t_end - 1e-11) ts[nt++] = t; }
    if (fabs(vy) > 1e-12) for (int k = 0; k <= GY; k++) { double t = (k - y0) / vy; if (t > 1e-11 && t < t_end - 1e-11) ts[nt++] = t; }
    for (int k = 1; k <= GZ; k++) {
        double disc = b * b - 4.0 * a * (c - k);
        if (disc >= 0.0) {
            double sq = sqrt(disc);
            double t1 = (-b + sq) / (2.0 * a), t2 = (-b - sq) / (2.0 * a);
            if (t1 > 1e-11 && t1 < t_end - 1e-11) ts[nt++] = t1;
            if (t2 > 1e-11 && t2 < t_end - 1e-11) ts[nt++] = t2;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);
    int len = 0, prev = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + vx * tm, ym = y0 + vy * tm, zm_t = (a * tm + b) * tm + c;
        if (xm < 0.0 || xm >= GX || ym < 0.0 || ym >= GY || zm_t < 0.0) break;
        int ix = (int)floor(xm), iy = (int)floor(ym), iz = (int)floor(zm_t);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY || iz < 0) break;
        if (iz >= GZ) continue;
        int idx = cell_idx(ix, iy, iz);
        if (idx != prev && len < MAX_PATH) {
            sh->cells[len++] = (uint16_t)idx; prev = idx;
            if (is_core(ix, iy, iz)) break;
        }
    }
    sh->len = (uint8_t)len;
}

static void trace_ram(double x0, double y0, double xt, double yt, shot_t *sh) {
    double vx = xt - x0, vy = yt - y0;
    double ts[64]; int nt = 0;
    ts[nt++] = 0.0; ts[nt++] = 1.0;
    if (fabs(vx) > 1e-12) for (int k = 0; k <= GX; k++) { double t = (k - x0) / vx; if (t > 1e-11 && t < 1.0 - 1e-11) ts[nt++] = t; }
    if (fabs(vy) > 1e-12) for (int k = 0; k <= GY; k++) { double t = (k - y0) / vy; if (t > 1e-11 && t < 1.0 - 1e-11) ts[nt++] = t; }
    qsort(ts, nt, sizeof(double), cmp_double);
    int len = 0, prev = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + vx * tm, ym = y0 + vy * tm;
        if (xm < 0.0 || xm >= GX || ym < 0.0 || ym >= GY) break;
        int ix = (int)floor(xm), iy = (int)floor(ym);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) break;
        int idx = cell_idx(ix, iy, 0);
        if (idx != prev && len < MAX_PATH) {
            sh->cells[len++] = (uint16_t)idx; prev = idx;
            if (is_core(ix, iy, 0)) break;
        }
    }
    sh->len = (uint8_t)len;
}

static siege_t *gen_sieges(int num_sieges, uint64_t seed) {
    siege_t *arr = (siege_t *)malloc(sizeof(siege_t) * num_sieges);
    rng_t rng; rng_seed(&rng, seed);
    for (int s = 0; s < num_sieges; s++) {
        siege_t *sg = &arr[s];
        for (int n = 1; n <= MAX_WAVES; n++) {
            int nb = 4 + n, nf = (n % 2 == 0) ? n : 0, total_bf = nb + nf, idx = 0;
            for (int i = 0; i < nb; i++) {
                shot_t *sh = &sg->shots[n][idx++];
                sh->type = SHOT_BOULDER; sh->dmg = (uint16_t)(60 + 6 * n);
                double x0, y0; random_edge_point(&rng, &x0, &y0);
                trace_parabola(x0, y0, rng_normal(&rng, 12.0, 1.6), rng_normal(&rng, 12.0, 1.6), rng_range(&rng, 3.0, 9.0), sh);
            }
            for (int i = 0; i < nf; i++) {
                shot_t *sh = &sg->shots[n][idx++];
                sh->type = SHOT_FIREPOT; sh->dmg = 0;
                double x0, y0; random_edge_point(&rng, &x0, &y0);
                trace_parabola(x0, y0, rng_normal(&rng, 12.0, 2.4), rng_normal(&rng, 12.0, 2.4), rng_range(&rng, 3.0, 9.0), sh);
            }
            for (int i = total_bf - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                shot_t tmp = sg->shots[n][i]; sg->shots[n][i] = sg->shots[n][j]; sg->shots[n][j] = tmp;
            }
            if (n % 3 == 0) {
                for (int i = 0; i < 2; i++) {
                    shot_t *sh = &sg->shots[n][idx++];
                    sh->type = SHOT_RAM; sh->dmg = (uint16_t)(200 + 20 * n);
                    double x0, y0; random_edge_point(&rng, &x0, &y0);
                    trace_ram(x0, y0, rng_range(&rng, 11.1, 12.9), rng_range(&rng, 11.1, 12.9), sh);
                }
            }
            sg->count[n] = idx;
        }
    }
    return arr;
}

typedef struct {
    uint16_t idx;
    uint8_t x, y, z, type;
    int prio;
} block_def_t;

static void check_support(int16_t *hp, const block_def_t *blocks, int nblocks) {
    uint8_t dist[NCELLS];
    memset(dist, 255, sizeof(dist));
    uint16_t q0[1200], q1[1200], q2[1200];
    int h0 = 0, t0 = 0, h1 = 0, t1 = 0, h2 = 0, t2 = 0;
    for (int i = 0; i < nblocks; i++) {
        uint16_t idx = blocks[i].idx;
        if (hp[idx] > 0) {
            int z = blocks[i].z;
            if (z == 0 || (z == 2 && (blocks[i].x == 11 || blocks[i].x == 12) && (blocks[i].y == 11 || blocks[i].y == 12))) {
                dist[idx] = 0; q0[t0++] = idx;
            }
        }
    }
    while (h0 < t0) {
        uint16_t u = q0[h0++];
        int z = u / (GX * GY), rem = u % (GX * GY), y = rem / GX, x = rem % GX;
        if (z + 1 < GZ) { uint16_t up = u + GX * GY; if (hp[up] > 0 && dist[up] > 0) { dist[up] = 0; q0[t0++] = up; } }
        if (x + 1 < GX) { uint16_t v = u + 1;  if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
        if (x - 1 >= 0) { uint16_t v = u - 1;  if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
        if (y + 1 < GY) { uint16_t v = u + GX; if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
        if (y - 1 >= 0) { uint16_t v = u - GX; if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
    }
    while (h1 < t1) {
        uint16_t u = q1[h1++];
        int z = u / (GX * GY), rem = u % (GX * GY), y = rem / GX, x = rem % GX;
        if (z + 1 < GZ) { uint16_t up = u + GX * GY; if (hp[up] > 0 && dist[up] > 1) { dist[up] = 1; q1[t1++] = up; } }
        if (x + 1 < GX) { uint16_t v = u + 1;  if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
        if (x - 1 >= 0) { uint16_t v = u - 1;  if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
        if (y + 1 < GY) { uint16_t v = u + GX; if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
        if (y - 1 >= 0) { uint16_t v = u - GX; if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
    }
    while (h2 < t2) {
        uint16_t u = q2[h2++];
        int z = u / (GX * GY);
        if (z + 1 < GZ) { uint16_t up = u + GX * GY; if (hp[up] > 0 && dist[up] > 2) { dist[up] = 2; q2[t2++] = up; } }
    }
    for (int i = 0; i < nblocks; i++) {
        uint16_t idx = blocks[i].idx;
        if (hp[idx] > 0 && dist[idx] > 2) hp[idx] = 0;
    }
}

static inline int has_supported_neighbor(const int16_t *hp, uint16_t u) {
    int z = u / (GX * GY), rem = u % (GX * GY), y = rem / GX, x = rem % GX;
    if (z + 1 < GZ && hp[u + GX * GY] > 0) return 1;
    if (x + 1 < GX && hp[u + 1] > 0) return 1;
    if (x - 1 >= 0 && hp[u - 1] > 0) return 1;
    if (y + 1 < GY && hp[u + GX] > 0) return 1;
    if (y - 1 >= 0 && hp[u - GX] > 0) return 1;
    return 0;
}

static double eval_single(const siege_t *sieges, int ns, const block_def_t *blocks, int nblocks, int init_cost) {
    uint8_t btype[NCELLS];
    int16_t init_hp[NCELLS], hp[NCELLS];
    memset(btype, 0, sizeof(btype));
    memset(init_hp, 0, sizeof(init_hp));
    for (int x = 11; x <= 12; x++)
        for (int y = 11; y <= 12; y++)
            for (int z = 0; z <= 1; z++)
                btype[cell_idx(x, y, z)] = B_CORE;
    for (int i = 0; i < nblocks; i++) {
        btype[blocks[i].idx] = blocks[i].type;
        init_hp[blocks[i].idx] = (int16_t)B_HP[blocks[i].type];
    }

    long total = 0;
    for (int s = 0; s < ns; s++) {
        memcpy(hp, init_hp, sizeof(hp));
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        const siege_t *sg = &sieges[s];
        for (int n = 1; n <= MAX_WAVES; n++) {
            int nshots = sg->count[n], fallen = 0;
            for (int k = 0; k < nshots; k++) {
                const shot_t *sh = &sg->shots[n][k];
                if (sh->type != SHOT_FIREPOT) {
                    int dmg = sh->dmg;
                    for (int p = 0; p < sh->len; p++) {
                        uint16_t c = sh->cells[p];
                        if (btype[c] == B_CORE) {
                            core_hp -= dmg;
                            if (core_hp <= 0) fallen = 1;
                            break;
                        }
                        if (hp[c] > 0) {
                            if (hp[c] > dmg) { hp[c] -= (int16_t)dmg; break; }
                            else {
                                dmg -= hp[c]; hp[c] = 0;
                                if (has_supported_neighbor(hp, c)) check_support(hp, blocks, nblocks);
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (fallen) break;
                } else {
                    for (int p = 0; p < sh->len; p++) {
                        uint16_t c = sh->cells[p];
                        if (btype[c] == B_CORE) break;
                        if (hp[c] > 0) {
                            if (btype[c] == B_WOOD) {
                                uint16_t fq[16]; int fh = 0, ft = 0;
                                fq[ft++] = c; hp[c] = 0;
                                while (fh < ft) {
                                    uint16_t u = fq[fh++];
                                    if (ft >= 8) continue;
                                    int uz = u / (GX * GY), urem = u % (GX * GY), uy = urem / GX, ux = urem % GX;
                                    if (uz + 1 < GZ && ft < 8) { uint16_t v = u + GX * GY; if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; } }
                                    if (ux + 1 < GX && ft < 8) { uint16_t v = u + 1;       if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; } }
                                    if (ux - 1 >= 0 && ft < 8) { uint16_t v = u - 1;       if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; } }
                                    if (uy + 1 < GY && ft < 8) { uint16_t v = u + GX;      if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; } }
                                    if (uy - 1 >= 0 && ft < 8) { uint16_t v = u - GX;      if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; } }
                                    if (uz - 1 >= 0 && ft < 8) { uint16_t v = u - GX * GY; if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; } }
                                }
                                check_support(hp, blocks, nblocks);
                            }
                            break;
                        }
                    }
                }
            }
            if (fallen) break;
            survived = n;
            if (n == MAX_WAVES) break;
            if (coins > 0) {
                for (int i = 0; i < nblocks; i++) {
                    uint16_t idx = blocks[i].idx;
                    if (hp[idx] == 0) {
                        uint8_t t = blocks[i].type;
                        int c = B_COST[t];
                        if (coins >= c) {
                            int z = blocks[i].z;
                            int ok = (z == 0) || (z == 2 && (blocks[i].x == 11 || blocks[i].x == 12) && (blocks[i].y == 11 || blocks[i].y == 12)) || (hp[idx - GX * GY] > 0);
                            if (ok) { coins -= c; hp[idx] = (int16_t)B_HP[t]; if (coins == 0) break; }
                        }
                    }
                }
            }
        }
        total += survived;
    }
    return (double)total / (double)ns;
}

typedef struct {
    int dx, dy, npts;
    int xs[8], ys[8];
} col_orbit_t;

static col_orbit_t g_cols[78];
static int g_col_id[12][12];

static void init_orbits(void) {
    int cid = 0;
    for (int dx = 0; dx < 12; dx++) {
        for (int dy = 0; dy <= dx; dy++) {
            g_col_id[dx][dy] = cid; g_col_id[dy][dx] = cid;
            col_orbit_t *co = &g_cols[cid];
            co->dx = dx; co->dy = dy; co->npts = 0;
            int x_opts[2] = {11 - dx, 12 + dx}, y_opts[2] = {11 - dy, 12 + dy};
            for (int a = 0; a < 2; a++) {
                for (int b = 0; b < 2; b++) {
                    co->xs[co->npts] = x_opts[a]; co->ys[co->npts] = y_opts[b]; co->npts++;
                    if (dx != dy) { co->xs[co->npts] = y_opts[b]; co->ys[co->npts] = x_opts[a]; co->npts++; }
                }
            }
            cid++;
        }
    }
}

typedef struct {
    uint8_t state[78][10];
    int16_t prio[78][10];
} genome_t;

static int cmp_block_prio(const void *a, const void *b) {
    const block_def_t *ba = (const block_def_t *)a, *bb = (const block_def_t *)b;
    if (ba->prio != bb->prio) return ba->prio - bb->prio;
    if (ba->z != bb->z) return (int)ba->z - (int)bb->z;
    return (int)ba->idx - (int)bb->idx;
}

static int decode_genome(const genome_t *g, block_def_t *out_blocks, int *out_cost) {
    int n = 0, cost = 0;
    int col_prev_prio[GX][GY];
    for (int x = 0; x < GX; x++) for (int y = 0; y < GY; y++) col_prev_prio[x][y] = -1000000;

    for (int z = 0; z < GZ; z++) {
        for (int c = 0; c < 78; c++) {
            uint8_t st = g->state[c][z];
            if (st == 0) continue;
            int dx = g_cols[c].dx, dy = g_cols[c].dy;
            if (dx == 0 && dy == 0 && z <= 1) return -1;
            if (z == 0 && dx <= 2 && dy <= 2) return -1;

            int raw_p = g->prio[c][z];
            for (int k = 0; k < g_cols[c].npts; k++) {
                int x = g_cols[c].xs[k], y = g_cols[c].ys[k];
                int par = (x + y + z) & 1;
                uint8_t bt = 0;
                if (st <= 3) bt = st;
                else if (st == 4) bt = (par == 0) ? B_WOOD : 0;
                else if (st == 5) bt = (par == 0) ? B_WOOD : B_STONE;
                else if (st == 6) bt = (par == 1) ? B_WOOD : 0;
                else if (st == 7) bt = (par == 1) ? B_WOOD : B_STONE;
                if (bt == 0) continue;

                cost += B_COST[bt];
                if (cost > 1000) return -1;

                int eff_p = raw_p;
                if (eff_p <= col_prev_prio[x][y]) eff_p = col_prev_prio[x][y] + 1;
                col_prev_prio[x][y] = eff_p;

                out_blocks[n].idx = (uint16_t)cell_idx(x, y, z);
                out_blocks[n].x = (uint8_t)x;
                out_blocks[n].y = (uint8_t)y;
                out_blocks[n].z = (uint8_t)z;
                out_blocks[n].type = bt;
                out_blocks[n].prio = eff_p;
                n++;
            }
        }
    }

    int16_t hp[NCELLS];
    memset(hp, 0, sizeof(hp));
    for (int i = 0; i < n; i++) hp[out_blocks[i].idx] = (int16_t)B_HP[out_blocks[i].type];
    check_support(hp, out_blocks, n);
    for (int i = 0; i < n; i++) if (hp[out_blocks[i].idx] == 0) return -1;

    qsort(out_blocks, n, sizeof(block_def_t), cmp_block_prio);
    *out_cost = cost;
    return n;
}

static void save_fort_json(const block_def_t *blocks, int nblocks, const char *path) {
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    static const char *tnames[4] = {"", "wood", "stone", "iron"};
    fprintf(f, "{\"blocks\":[");
    for (int i = 0; i < nblocks; i++) {
        if (i > 0) fprintf(f, ",");
        fprintf(f, "{\"x\":%d,\"y\":%d,\"z\":%d,\"type\":\"%s\"}",
                blocks[i].x, blocks[i].y, blocks[i].z, tnames[blocks[i].type]);
    }
    fprintf(f, "]}");
    fclose(f);
    rename(tmp, path);
}

static void make_seed_genome(genome_t *g, int variant) {
    memset(g, 0, sizeof(*g));
    for (int c = 0; c < 78; c++) {
        int dx = g_cols[c].dx, dy = g_cols[c].dy;
        double ed = hypot(dx, dy);
        for (int z = 0; z < GZ; z++) g->prio[c][z] = (int16_t)(ed * 30.0 + z * 3);
    }
    if (variant == 0) {
        for (int c = 0; c < 78; c++) {
            int dx = g_cols[c].dx, dy = g_cols[c].dy;
            double ed = hypot(dx, dy);
            if (dx == 3 && dy <= 2) { g->state[c][0] = B_STONE; g->state[c][1] = B_STONE; }
            if (dx <= 2 && !(dx == 0 && dy == 0) && ed <= 2.9) g->state[c][1] = B_STONE;
            for (int z = 0; z <= 5; z++) {
                if (dx == 0 && dy == 0 && z <= 1) continue;
                if (z == 0 && dx <= 2) continue;
                if (ed <= 3.1 && z <= (int)round(4.5 - 0.7 * ed)) g->state[c][z] = B_STONE;
            }
            if (dx >= 3) {
                if (ed <= 4.5) g->state[c][0] = B_STONE;
                else if (dx <= 10 && ed <= 9.8) g->state[c][0] = B_WOOD;
            }
        }
    } else if (variant == 1) {
        // Smaller upfront cost (~550 coins -> 450 repair coins!)
        for (int c = 0; c < 78; c++) {
            int dx = g_cols[c].dx, dy = g_cols[c].dy;
            double ed = hypot(dx, dy);
            if (dx == 3 && dy <= 1) { g->state[c][0] = B_STONE; g->state[c][1] = B_STONE; }
            if (dx <= 2 && !(dx == 0 && dy == 0) && ed <= 2.25) g->state[c][1] = B_STONE;
            for (int z = 2; z <= 4; z++) {
                if (ed <= 2.25 && z <= (int)round(4.2 - 0.7 * ed)) g->state[c][z] = B_STONE;
            }
            if (dx >= 3 && dx <= 9 && ed <= 8.6) {
                if (dy <= 1 && dx <= 5) g->state[c][0] = B_STONE;
                else g->state[c][0] = 4; // checkerboard wood!
            }
        }
    } else {
        // Ground-repairable d=3,4 + core tower + overhang z=2 from core!
        for (int c = 0; c < 78; c++) {
            int dx = g_cols[c].dx, dy = g_cols[c].dy;
            double ed = hypot(dx, dy);
            if (dx == 0 && dy == 0) {
                for (int z = 2; z <= 5; z++) g->state[c][z] = B_STONE;
            } else if (dx <= 2 && ed <= 2.1) {
                g->state[c][2] = B_STONE; // supported in <=2 steps from core top z=2!
                g->state[c][3] = B_STONE;
            } else if (dx == 3 && ed <= 3.7) {
                for (int z = 0; z <= 4; z++) g->state[c][z] = B_STONE;
            } else if (dx >= 3 && dx <= 9 && ed <= 9.2) {
                if (ed <= 4.3) g->state[c][0] = B_STONE;
                else g->state[c][0] = B_WOOD;
            }
        }
    }
}

#define NW 9
static siege_t *g_train_sg = NULL;
static siege_t *g_val_sg = NULL;
static int g_ntrain = 240;
static int g_nval = 800;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static genome_t g_best_genome;
static double g_best_val = 0.0;
static double g_best_train = 0.0;
static int g_best_cost = 0, g_best_nb = 0;
static long g_total_iters = 0;
static struct timespec g_ts0;
static double g_sa_sec = 40.0;

typedef struct { int wid; } worker_arg_t;

static void *sa_worker(void *arg) {
    int wid = ((worker_arg_t *)arg)->wid;
    rng_t rng; rng_seed(&rng, 100003ULL * (uint64_t)(wid + 1) + (uint64_t)time(NULL));
    block_def_t *buf = (block_def_t *)malloc(sizeof(block_def_t) * NCELLS);

    genome_t cur;
    pthread_mutex_lock(&g_lock);
    if (wid < 6) cur = g_best_genome;
    else make_seed_genome(&cur, wid % 3);
    pthread_mutex_unlock(&g_lock);

    int cur_cost = 0, cur_nb = decode_genome(&cur, buf, &cur_cost);
    if (cur_nb <= 0) { make_seed_genome(&cur, 0); cur_nb = decode_genome(&cur, buf, &cur_cost); }
    double cur_sc = eval_single(g_train_sg, g_ntrain, buf, cur_nb, cur_cost);

    int local_it = 0, stale = 0;
    while (1) {
        struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
        double elapsed = (now.tv_sec - g_ts0.tv_sec) + 1e-9 * (now.tv_nsec - g_ts0.tv_nsec);
        if (elapsed >= g_sa_sec) break;

        double progress = elapsed / g_sa_sec;
        double temp = 0.10 * pow(0.03, progress);

        // Periodically re-sync lagging chains to global best
        if (stale > 450) {
            pthread_mutex_lock(&g_lock);
            cur = g_best_genome;
            pthread_mutex_unlock(&g_lock);
            cur_nb = decode_genome(&cur, buf, &cur_cost);
            cur_sc = eval_single(g_train_sg, g_ntrain, buf, cur_nb, cur_cost);
            stale = 0;
        }

        genome_t cand = cur;
        int mtype = (int)(rng_next(&rng) % 100);
        if (mtype < 55) {
            int dx = (int)(rng_next(&rng) % 12);
            int dy = (int)(rng_next(&rng) % (dx + 1));
            int c = g_col_id[dx][dy];
            int z = (dx >= 5) ? ((rng_next(&rng) % 5 == 0) ? (int)(rng_next(&rng) % 4) : 0) : (int)(rng_next(&rng) % 8);
            uint8_t ns = (uint8_t)(rng_next(&rng) % 8);
            if (ns == cand.state[c][z]) ns = 0;
            cand.state[c][z] = ns;
        } else if (mtype < 80) {
            for (int q = 0; q < 2; q++) {
                int dx = (int)(rng_next(&rng) % 12);
                int dy = (int)(rng_next(&rng) % (dx + 1));
                int c = g_col_id[dx][dy];
                int z = (dx >= 5) ? 0 : (int)(rng_next(&rng) % 7);
                cand.state[c][z] = (q == 0) ? (uint8_t)(rng_next(&rng) % 8) : (uint8_t)(rng_next(&rng) % 3);
            }
        } else {
            int c = (int)(rng_next(&rng) % 78);
            int z = (int)(rng_next(&rng) % 8);
            int mode = (int)(rng_next(&rng) % 3);
            if (mode == 0) cand.prio[c][z] = (int16_t)((int)(rng_next(&rng) % 3000) - 500);
            else if (mode == 1) cand.prio[c][z] += (int16_t)((int)(rng_next(&rng) % 201) - 100);
            else {
                int delta = (int)(rng_next(&rng) % 801) - 400;
                for (int zz = 0; zz < GZ; zz++) cand.prio[c][zz] += (int16_t)delta;
            }
        }

        int cand_cost = 0;
        int cand_nb = decode_genome(&cand, buf, &cand_cost);
        if (cand_nb <= 0) continue;

        local_it++;
        double sc = eval_single(g_train_sg, g_ntrain, buf, cand_nb, cand_cost);
        double diff = sc - cur_sc;
        if (diff >= 0.0 || rng_uniform(&rng) < exp(diff / temp)) {
            cur = cand; cur_sc = sc; cur_cost = cand_cost; cur_nb = cand_nb;
            if (diff > 0.001) stale = 0; else stale++;

            if (sc > g_best_train - 0.03) {
                double vl = eval_single(g_val_sg, g_nval, buf, cand_nb, cand_cost);
                pthread_mutex_lock(&g_lock);
                if (vl > g_best_val) {
                    g_best_val = vl;
                    if (sc > g_best_train) g_best_train = sc;
                    g_best_genome = cand;
                    g_best_cost = cand_cost;
                    g_best_nb = cand_nb;
                    save_fort_json(buf, cand_nb, "fort.json");
                    FILE *gf = fopen("best_genome.bin", "wb");
                    if (gf) { fwrite(&cand, sizeof(genome_t), 1, gf); fclose(gf); }
                    printf("[%.1fs W%d it=%d] NEW BEST val=%.3f train=%.3f n=%d cost=%d (rep=%d)\n",
                           elapsed, wid, local_it, vl, sc, cand_nb, cand_cost, 1000 - cand_cost);
                    fflush(stdout);
                } else if (sc > g_best_train) {
                    g_best_train = sc;
                }
                pthread_mutex_unlock(&g_lock);
            }
        } else {
            stale++;
        }
    }

    pthread_mutex_lock(&g_lock);
    g_total_iters += local_it;
    pthread_mutex_unlock(&g_lock);
    free(buf);
    return NULL;
}

int main(int argc, char **argv) {
    g_sa_sec = (argc > 1) ? atof(argv[1]) : 40.0;
    init_orbits();
    printf("Generating %d train + %d val sieges...\n", g_ntrain, g_nval);
    fflush(stdout);
    g_train_sg = gen_sieges(g_ntrain, 20261222ULL);
    g_val_sg   = gen_sieges(g_nval, 99999991ULL);

    block_def_t *buf = (block_def_t *)malloc(sizeof(block_def_t) * NCELLS);

    // Check if best_genome.bin exists from prior run!
    FILE *gf = fopen("best_genome.bin", "rb");
    if (gf) {
        if (fread(&g_best_genome, sizeof(genome_t), 1, gf) == 1) {
            int cost = 0, nb = decode_genome(&g_best_genome, buf, &cost);
            if (nb > 0) {
                g_best_train = eval_single(g_train_sg, g_ntrain, buf, nb, cost);
                g_best_val   = eval_single(g_val_sg, g_nval, buf, nb, cost);
                g_best_cost = cost; g_best_nb = nb;
                printf("Loaded best_genome.bin: n=%d cost=%d train=%.3f val=%.3f\n", nb, cost, g_best_train, g_best_val);
            }
        }
        fclose(gf);
    }

    for (int v = 0; v < 3; v++) {
        genome_t g; make_seed_genome(&g, v);
        int cost = 0, nb = decode_genome(&g, buf, &cost);
        if (nb > 0) {
            double tr = eval_single(g_train_sg, g_ntrain, buf, nb, cost);
            double vl = eval_single(g_val_sg, g_nval, buf, nb, cost);
            printf("Seed %d: n=%d cost=%d train=%.3f val=%.3f\n", v, nb, cost, tr, vl);
            if (vl > g_best_val) {
                g_best_val = vl; g_best_train = tr; g_best_genome = g;
                g_best_cost = cost; g_best_nb = nb;
                save_fort_json(buf, nb, "fort.json");
                FILE *f2 = fopen("best_genome.bin", "wb");
                if (f2) { fwrite(&g, sizeof(genome_t), 1, f2); fclose(f2); }
            }
        }
    }
    fflush(stdout);

    clock_gettime(CLOCK_MONOTONIC, &g_ts0);
    pthread_t th[NW];
    worker_arg_t wargs[NW];
    for (int i = 0; i < NW; i++) {
        wargs[i].wid = i;
        pthread_create(&th[i], NULL, sa_worker, &wargs[i]);
    }
    for (int i = 0; i < NW; i++) pthread_join(th[i], NULL);

    printf("SA finished: total_iters=%ld best_val=%.3f n=%d cost=%d (rep=%d)\n",
           g_total_iters, g_best_val, g_best_nb, g_best_cost, 1000 - g_best_cost);
    free(buf); free(g_train_sg); free(g_val_sg);
    return 0;
}
