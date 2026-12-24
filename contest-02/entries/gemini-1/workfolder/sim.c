#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define GX 24
#define GY 24
#define GZ 10
#define NCELLS (GX * GY * GZ)
#define MAX_WAVES 40
#define MAX_PATH 80

// Block types
#define B_NONE  0
#define B_WOOD  1
#define B_STONE 2
#define B_IRON  3
#define B_CORE  4

static const int B_COST[4] = {0, 1, 3, 14};
static const int B_HP[4]   = {0, 30, 80, 240};

static inline int cell_idx(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

// Fast xoshiro256** PRNG
typedef struct {
    uint64_t s[4];
} rng_t;

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static inline uint64_t rng_next(rng_t *r) {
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

static double rng_normal(rng_t *r, double mean, double std) {
    double u1 = rng_uniform(r);
    if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_uniform(r);
    double z = sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);
    return mean + std * z;
}

// Precomputed shot
#define SHOT_BOULDER 0
#define SHOT_FIREPOT 1
#define SHOT_RAM     2

typedef struct {
    uint8_t type;
    uint8_t len;
    uint16_t dmg;
    uint16_t cells[MAX_PATH];
} shot_t;

// Max shots in 40 waves: 980 boulders + 420 firepots + 26 rams = 1426
#define MAX_WAVE_SHOTS 90
typedef struct {
    int count[MAX_WAVES + 1];
    shot_t shots[MAX_WAVES + 1][MAX_WAVE_SHOTS];
} siege_t;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static void random_edge_point(rng_t *r, double *x0, double *y0) {
    int edge = (int)(rng_next(r) & 3ULL);
    double p = rng_range(r, 0.5, 23.5);
    if (edge == 0)      { *x0 = 0.0;  *y0 = p; }
    else if (edge == 1) { *x0 = 24.0; *y0 = p; }
    else if (edge == 2) { *x0 = p;    *y0 = 0.0; }
    else                { *x0 = p;    *y0 = 24.0; }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double zm, shot_t *sh) {
    double vx = xt - x0;
    double vy = yt - y0;
    double a = 3.0 - 4.0 * zm;
    double b = 4.0 * zm - 2.5;
    double c = 0.5;

    // Ground hit: a*t^2 + b*t + c = 0, a < 0, c > 0 -> positive root
    double disc0 = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc0)) / (2.0 * a);

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(vx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = ((double)k - x0) / vx;
            if (t > 1e-11 && t < t_end - 1e-11) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = ((double)k - y0) / vy;
            if (t > 1e-11 && t < t_end - 1e-11) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= GZ; k++) {
        double ck = c - (double)k;
        double disc = b * b - 4.0 * a * ck;
        if (disc >= 0.0) {
            double sq = sqrt(disc);
            double t1 = (-b + sq) / (2.0 * a);
            double t2 = (-b - sq) / (2.0 * a);
            if (t1 > 1e-11 && t1 < t_end - 1e-11) ts[nt++] = t1;
            if (t2 > 1e-11 && t2 < t_end - 1e-11) ts[nt++] = t2;
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int len = 0;
    int prev = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + vx * tm;
        double ym = y0 + vy * tm;
        double zm_t = (a * tm + b) * tm + c;
        if (xm < 0.0 || xm >= (double)GX || ym < 0.0 || ym >= (double)GY) {
            break; // Exited grid horizontally; linear x(t),y(t) never re-enters
        }
        if (zm_t < 0.0) break;
        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        int iz = (int)floor(zm_t);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) break;
        if (iz < 0) break;
        if (iz >= GZ) continue; // Above grid, may descend back in
        int idx = cell_idx(ix, iy, iz);
        if (idx != prev) {
            if (len < MAX_PATH) {
                sh->cells[len++] = (uint16_t)idx;
                prev = idx;
                if (is_core(ix, iy, iz)) {
                    // Any shot stops at the core if it ever reaches it!
                    break;
                }
            }
        }
    }
    sh->len = (uint8_t)len;
}

static void trace_ram(double x0, double y0, double xt, double yt, shot_t *sh) {
    double vx = xt - x0;
    double vy = yt - y0;
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    if (fabs(vx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = ((double)k - x0) / vx;
            if (t > 1e-11 && t < 1.0 - 1e-11) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = ((double)k - y0) / vy;
            if (t > 1e-11 && t < 1.0 - 1e-11) ts[nt++] = t;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);

    int len = 0;
    int prev = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + vx * tm;
        double ym = y0 + vy * tm;
        if (xm < 0.0 || xm >= (double)GX || ym < 0.0 || ym >= (double)GY) break;
        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) break;
        int idx = cell_idx(ix, iy, 0);
        if (idx != prev) {
            if (len < MAX_PATH) {
                sh->cells[len++] = (uint16_t)idx;
                prev = idx;
                if (is_core(ix, iy, 0)) break;
            }
        }
    }
    sh->len = (uint8_t)len;
}

static siege_t *g_sieges = NULL;
static int g_num_sieges = 0;

void init_sieges(int num_sieges, uint64_t seed) {
    if (g_sieges) free(g_sieges);
    g_sieges = (siege_t *)malloc(sizeof(siege_t) * num_sieges);
    g_num_sieges = num_sieges;
    rng_t rng;
    rng_seed(&rng, seed);

    for (int s = 0; s < num_sieges; s++) {
        siege_t *sg = &g_sieges[s];
        for (int n = 1; n <= MAX_WAVES; n++) {
            int nb = 4 + n;
            int nf = (n % 2 == 0) ? n : 0;
            int total_bf = nb + nf;
            int idx = 0;
            for (int i = 0; i < nb; i++) {
                shot_t *sh = &sg->shots[n][idx++];
                sh->type = SHOT_BOULDER;
                sh->dmg = (uint16_t)(60 + 6 * n);
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double xt = rng_normal(&rng, 12.0, 1.6);
                double yt = rng_normal(&rng, 12.0, 1.6);
                double zm = rng_range(&rng, 3.0, 9.0);
                trace_parabola(x0, y0, xt, yt, zm, sh);
            }
            for (int i = 0; i < nf; i++) {
                shot_t *sh = &sg->shots[n][idx++];
                sh->type = SHOT_FIREPOT;
                sh->dmg = 0;
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double xt = rng_normal(&rng, 12.0, 2.4);
                double yt = rng_normal(&rng, 12.0, 2.4);
                double zm = rng_range(&rng, 3.0, 9.0);
                trace_parabola(x0, y0, xt, yt, zm, sh);
            }
            // Fisher-Yates shuffle boulders and fire pots
            for (int i = total_bf - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                shot_t tmp = sg->shots[n][i];
                sg->shots[n][i] = sg->shots[n][j];
                sg->shots[n][j] = tmp;
            }
            if (n % 3 == 0) {
                for (int i = 0; i < 2; i++) {
                    shot_t *sh = &sg->shots[n][idx++];
                    sh->type = SHOT_RAM;
                    sh->dmg = (uint16_t)(200 + 20 * n);
                    double x0, y0;
                    random_edge_point(&rng, &x0, &y0);
                    double xt = rng_range(&rng, 11.1, 12.9);
                    double yt = rng_range(&rng, 11.1, 12.9);
                    trace_ram(x0, y0, xt, yt, sh);
                }
            }
            sg->count[n] = idx;
        }
    }
}

typedef struct {
    uint16_t idx;
    uint8_t x, y, z, type;
} block_def_t;

// Support check using active block list + 3-bucket BFS
static void check_support(int16_t *hp, const block_def_t *blocks, int nblocks) {
    uint8_t dist[NCELLS];
    memset(dist, 255, sizeof(dist));
    uint16_t q0[1200], q1[1200], q2[1200];
    int h0 = 0, t0 = 0, h1 = 0, t1 = 0, h2 = 0, t2 = 0;

    for (int i = 0; i < nblocks; i++) {
        uint16_t idx = blocks[i].idx;
        if (hp[idx] > 0) {
            int z = blocks[i].z;
            if (z == 0 || (z == 2 && (blocks[i].x == 11 || blocks[i].x == 12) &&
                                     (blocks[i].y == 11 || blocks[i].y == 12))) {
                dist[idx] = 0;
                q0[t0++] = idx;
            }
        }
    }

    while (h0 < t0) {
        uint16_t u = q0[h0++];
        int z = u / (GX * GY);
        int rem = u % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z + 1 < GZ) {
            uint16_t up = u + GX * GY;
            if (hp[up] > 0 && dist[up] > 0) {
                dist[up] = 0;
                q0[t0++] = up;
            }
        }
        if (x + 1 < GX) { uint16_t v = u + 1;  if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
        if (x - 1 >= 0) { uint16_t v = u - 1;  if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
        if (y + 1 < GY) { uint16_t v = u + GX; if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
        if (y - 1 >= 0) { uint16_t v = u - GX; if (hp[v] > 0 && dist[v] > 1) { dist[v] = 1; q1[t1++] = v; } }
    }

    while (h1 < t1) {
        uint16_t u = q1[h1++];
        int z = u / (GX * GY);
        int rem = u % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z + 1 < GZ) {
            uint16_t up = u + GX * GY;
            if (hp[up] > 0 && dist[up] > 1) {
                dist[up] = 1;
                q1[t1++] = up;
            }
        }
        if (x + 1 < GX) { uint16_t v = u + 1;  if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
        if (x - 1 >= 0) { uint16_t v = u - 1;  if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
        if (y + 1 < GY) { uint16_t v = u + GX; if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
        if (y - 1 >= 0) { uint16_t v = u - GX; if (hp[v] > 0 && dist[v] > 2) { dist[v] = 2; q2[t2++] = v; } }
    }

    while (h2 < t2) {
        uint16_t u = q2[h2++];
        int z = u / (GX * GY);
        if (z + 1 < GZ) {
            uint16_t up = u + GX * GY;
            if (hp[up] > 0 && dist[up] > 2) {
                dist[up] = 2;
                q2[t2++] = up;
            }
        }
    }

    for (int i = 0; i < nblocks; i++) {
        uint16_t idx = blocks[i].idx;
        if (hp[idx] > 0 && dist[idx] > 2) {
            hp[idx] = 0;
        }
    }
}

static inline int has_supported_neighbor(const int16_t *hp, uint16_t u) {
    int z = u / (GX * GY);
    int rem = u % (GX * GY);
    int y = rem / GX;
    int x = rem % GX;
    if (z + 1 < GZ && hp[u + GX * GY] > 0) return 1;
    if (x + 1 < GX && hp[u + 1] > 0) return 1;
    if (x - 1 >= 0 && hp[u - 1] > 0) return 1;
    if (y + 1 < GY && hp[u + GX] > 0) return 1;
    if (y - 1 >= 0 && hp[u - GX] > 0) return 1;
    return 0;
}

// Validate fort: returns 0 if valid, >0 error code
int validate_fort(int nblocks, const int *xs, const int *ys, const int *zs, const int *types) {
    int16_t hp[NCELLS];
    memset(hp, 0, sizeof(hp));
    block_def_t *blocks = (block_def_t *)malloc(sizeof(block_def_t) * (nblocks + 1));
    int cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int x = xs[i], y = ys[i], z = zs[i], t = types[i];
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) { free(blocks); return 1; }
        if (t < 1 || t > 3) { free(blocks); return 2; }
        if (is_core(x, y, z)) { free(blocks); return 3; }
        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) { free(blocks); return 4; }
        int idx = cell_idx(x, y, z);
        if (hp[idx] != 0) { free(blocks); return 5; }
        hp[idx] = (int16_t)B_HP[t];
        cost += B_COST[t];
        blocks[i].idx = (uint16_t)idx;
        blocks[i].x = (uint8_t)x;
        blocks[i].y = (uint8_t)y;
        blocks[i].z = (uint8_t)z;
        blocks[i].type = (uint8_t)t;
    }
    if (cost > 1000) { free(blocks); return 6; }
    check_support(hp, blocks, nblocks);
    for (int i = 0; i < nblocks; i++) {
        if (hp[blocks[i].idx] == 0) { free(blocks); return 7; }
    }
    free(blocks);
    return 0;
}

double eval_fort(int nblocks, const int *xs, const int *ys, const int *zs, const int *types,
                 int max_sieges, int *out_scores) {
    if (!g_sieges || g_num_sieges == 0) return -1.0;
    int ns = (max_sieges > 0 && max_sieges < g_num_sieges) ? max_sieges : g_num_sieges;

    block_def_t *blocks = (block_def_t *)malloc(sizeof(block_def_t) * (nblocks + 1));
    uint8_t btype[NCELLS];
    memset(btype, 0, sizeof(btype));
    for (int x = 11; x <= 12; x++)
        for (int y = 11; y <= 12; y++)
            for (int z = 0; z <= 1; z++)
                btype[cell_idx(x, y, z)] = B_CORE;

    int init_cost = 0;
    int has_overhang = 0;
    for (int i = 0; i < nblocks; i++) {
        int idx = cell_idx(xs[i], ys[i], zs[i]);
        blocks[i].idx = (uint16_t)idx;
        blocks[i].x = (uint8_t)xs[i];
        blocks[i].y = (uint8_t)ys[i];
        blocks[i].z = (uint8_t)zs[i];
        blocks[i].type = (uint8_t)types[i];
        btype[idx] = (uint8_t)types[i];
        init_cost += B_COST[types[i]];
    }
    // Check if any block in fort has no direct ground/core/block underneath in initial design
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
        if (z == 0) continue;
        if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) continue;
        int below = cell_idx(x, y, z - 1);
        if (btype[below] == 0) { has_overhang = 1; break; }
    }

    int16_t init_hp[NCELLS];
    memset(init_hp, 0, sizeof(init_hp));
    for (int i = 0; i < nblocks; i++) {
        init_hp[blocks[i].idx] = (int16_t)B_HP[blocks[i].type];
    }

    int16_t hp[NCELLS];
    long total_waves = 0;

    for (int s = 0; s < ns; s++) {
        memcpy(hp, init_hp, sizeof(hp));
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        const siege_t *sg = &g_sieges[s];

        for (int n = 1; n <= MAX_WAVES; n++) {
            int nshots = sg->count[n];
            int fallen = 0;
            for (int k = 0; k < nshots; k++) {
                const shot_t *sh = &sg->shots[n][k];
                if (sh->type == SHOT_BOULDER || sh->type == SHOT_RAM) {
                    int dmg = sh->dmg;
                    for (int p = 0; p < sh->len; p++) {
                        uint16_t c = sh->cells[p];
                        if (btype[c] == B_CORE) {
                            core_hp -= dmg;
                            if (core_hp <= 0) { fallen = 1; }
                            break;
                        }
                        if (hp[c] > 0) {
                            if (hp[c] > dmg) {
                                hp[c] -= (int16_t)dmg;
                                break;
                            } else {
                                dmg -= hp[c];
                                hp[c] = 0;
                                if (!has_overhang) {
                                    // Pure vertical columns: breaking c only drops blocks directly above c!
                                    int cz = c / (GX * GY);
                                    uint16_t up = c + GX * GY;
                                    for (int zz = cz + 1; zz < GZ; zz++, up += GX * GY) {
                                        // Wait: a block above c might STILL be supported sideways by adjacent columns!
                                        // So DO NOT assume pure vertical drop! Always check properly!
                                        break;
                                    }
                                }
                                if (has_supported_neighbor(hp, c)) {
                                    check_support(hp, blocks, nblocks);
                                }
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (fallen) break;
                } else {
                    // Fire pot
                    for (int p = 0; p < sh->len; p++) {
                        uint16_t c = sh->cells[p];
                        if (btype[c] == B_CORE) {
                            break;
                        }
                        if (hp[c] > 0) {
                            if (btype[c] == B_WOOD) {
                                // BFS up, +x, -x, +y, -y, down, max 8 wood blocks
                                uint16_t fq[16];
                                int fh = 0, ft = 0;
                                fq[ft++] = c;
                                hp[c] = 0;
                                while (fh < ft) {
                                    uint16_t u = fq[fh++];
                                    if (ft >= 8) continue;
                                    int uz = u / (GX * GY);
                                    int urem = u % (GX * GY);
                                    int uy = urem / GX;
                                    int ux = urem % GX;
                                    // Order: up, +x, -x, +y, -y, down
                                    if (uz + 1 < GZ && ft < 8) {
                                        uint16_t v = u + GX * GY;
                                        if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; }
                                    }
                                    if (ux + 1 < GX && ft < 8) {
                                        uint16_t v = u + 1;
                                        if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; }
                                    }
                                    if (ux - 1 >= 0 && ft < 8) {
                                        uint16_t v = u - 1;
                                        if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; }
                                    }
                                    if (uy + 1 < GY && ft < 8) {
                                        uint16_t v = u + GX;
                                        if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; }
                                    }
                                    if (uy - 1 >= 0 && ft < 8) {
                                        uint16_t v = u - GX;
                                        if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; }
                                    }
                                    if (uz - 1 >= 0 && ft < 8) {
                                        uint16_t v = u - GX * GY;
                                        if (hp[v] > 0 && btype[v] == B_WOOD) { hp[v] = 0; fq[ft++] = v; }
                                    }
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

            // Repair pass
            if (coins > 0) {
                for (int i = 0; i < nblocks; i++) {
                    uint16_t idx = blocks[i].idx;
                    if (hp[idx] == 0) {
                        uint8_t t = blocks[i].type;
                        int c = B_COST[t];
                        if (coins >= c) {
                            int z = blocks[i].z;
                            int ok = 0;
                            if (z == 0) ok = 1;
                            else if (z == 2 && (blocks[i].x == 11 || blocks[i].x == 12) &&
                                               (blocks[i].y == 11 || blocks[i].y == 12)) ok = 1;
                            else if (hp[idx - GX * GY] > 0) ok = 1;

                            if (ok) {
                                coins -= c;
                                hp[idx] = (int16_t)B_HP[t];
                                if (coins == 0) break;
                            }
                        }
                    }
                }
            }
        }
        if (out_scores) out_scores[s] = survived;
        total_waves += survived;
    }

    free(blocks);
    return (double)total_waves / (double)ns;
}

void diagnose_fort(int nblocks, const int *xs, const int *ys, const int *zs, const int *types, int ns) {
    if (!g_sieges || g_num_sieges == 0) return;
    if (ns > g_num_sieges) ns = g_num_sieges;

    block_def_t *blocks = (block_def_t *)malloc(sizeof(block_def_t) * (nblocks + 1));
    uint8_t btype[NCELLS];
    memset(btype, 0, sizeof(btype));
    for (int x = 11; x <= 12; x++)
        for (int y = 11; y <= 12; y++)
            for (int z = 0; z <= 1; z++)
                btype[cell_idx(x, y, z)] = B_CORE;

    int init_cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int idx = cell_idx(xs[i], ys[i], zs[i]);
        blocks[i].idx = (uint16_t)idx;
        blocks[i].x = (uint8_t)xs[i];
        blocks[i].y = (uint8_t)ys[i];
        blocks[i].z = (uint8_t)zs[i];
        blocks[i].type = (uint8_t)types[i];
        btype[idx] = (uint8_t)types[i];
        init_cost += B_COST[types[i]];
    }

    int16_t init_hp[NCELLS], hp[NCELLS];
    memset(init_hp, 0, sizeof(init_hp));
    for (int i = 0; i < nblocks; i++) init_hp[blocks[i].idx] = (int16_t)B_HP[blocks[i].type];

    int die_boulder = 0, die_ram = 0;
    long core_dmg_boulder = 0, core_dmg_ram = 0;
    long burned_blocks = 0, collapsed_blocks = 0, repaired_coins = 0, left_coins = 0;
    long unrepairable_skips = 0;
    long total_waves = 0;

    for (int s = 0; s < ns; s++) {
        memcpy(hp, init_hp, sizeof(hp));
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        const siege_t *sg = &g_sieges[s];

        for (int n = 1; n <= MAX_WAVES; n++) {
            int nshots = sg->count[n];
            int fallen = 0;
            for (int k = 0; k < nshots; k++) {
                const shot_t *sh = &sg->shots[n][k];
                if (sh->type == SHOT_BOULDER || sh->type == SHOT_RAM) {
                    int dmg = sh->dmg;
                    for (int p = 0; p < sh->len; p++) {
                        uint16_t c = sh->cells[p];
                        if (btype[c] == B_CORE) {
                            if (sh->type == SHOT_BOULDER) core_dmg_boulder += dmg;
                            else core_dmg_ram += dmg;
                            core_hp -= dmg;
                            if (core_hp <= 0) {
                                fallen = 1;
                                if (sh->type == SHOT_BOULDER) die_boulder++;
                                else die_ram++;
                            }
                            break;
                        }
                        if (hp[c] > 0) {
                            if (hp[c] > dmg) { hp[c] -= (int16_t)dmg; break; }
                            else {
                                dmg -= hp[c];
                                hp[c] = 0;
                                if (has_supported_neighbor(hp, c)) {
                                    int before = 0, after = 0;
                                    for (int q = 0; q < nblocks; q++) if (hp[blocks[q].idx] > 0) before++;
                                    check_support(hp, blocks, nblocks);
                                    for (int q = 0; q < nblocks; q++) if (hp[blocks[q].idx] > 0) after++;
                                    collapsed_blocks += (before - after);
                                }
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
                                uint16_t fq[16];
                                int fh = 0, ft = 0;
                                fq[ft++] = c;
                                hp[c] = 0;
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
                                burned_blocks += ft;
                                int before = 0, after = 0;
                                for (int q = 0; q < nblocks; q++) if (hp[blocks[q].idx] > 0) before++;
                                check_support(hp, blocks, nblocks);
                                for (int q = 0; q < nblocks; q++) if (hp[blocks[q].idx] > 0) after++;
                                collapsed_blocks += (before - after);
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
                            if (ok) { coins -= c; repaired_coins += c; hp[idx] = (int16_t)B_HP[t]; if (coins == 0) break; }
                            else unrepairable_skips++;
                        }
                    }
                }
            }
        }
        left_coins += coins;
        total_waves += survived;
    }
    printf("avg=%.2f | die_boulder=%d die_ram=%d | coreDmgB=%.1f coreDmgR=%.1f | burned=%.1f collapsed=%.1f unrepSkips=%.1f | initCost=%d repSpent=%.1f coinsLeft=%.1f\n",
           (double)total_waves / ns, die_boulder, die_ram,
           (double)core_dmg_boulder / ns, (double)core_dmg_ram / ns,
           (double)burned_blocks / ns, (double)collapsed_blocks / ns, (double)unrepairable_skips / ns,
           init_cost, (double)repaired_coins / ns, (double)left_coins / ns);
    free(blocks);
}
