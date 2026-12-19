#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#define GX 24
#define GY 24
#define GZ 10
#define MAX_BLOCKS 1005

typedef struct {
    int x, y, z;
    int type; // 1=wood, 2=stone, 3=iron
} BlockSpec;

static const int COST[4] = {0, 1, 3, 14};
static const int STRENGTH[4] = {0, 30, 80, 240};

// Fast RNG (xoshiro256**)
typedef struct {
    uint64_t s[4];
    int has_gauss;
    double gauss_next;
} RNG;

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static inline uint64_t rng_next(RNG *r) {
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

static void rng_seed(RNG *r, uint64_t seed) {
    uint64_t z = seed;
    for (int i = 0; i < 4; i++) {
        z += 0x9e3779b97f4a7c15ULL;
        uint64_t x = z;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        r->s[i] = x ^ (x >> 31);
    }
    r->has_gauss = 0;
    r->gauss_next = 0.0;
}

static inline double rng_uniform(RNG *r) {
    return (rng_next(r) >> 11) * 0x1.0p-53;
}

static inline double rng_range(RNG *r, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform(r);
}

static double rng_normal(RNG *r, double sigma) {
    if (r->has_gauss) {
        r->has_gauss = 0;
        return r->gauss_next * sigma;
    }
    double u, v, s;
    do {
        u = 2.0 * rng_uniform(r) - 1.0;
        v = 2.0 * rng_uniform(r) - 1.0;
        s = u * u + v * v;
    } while (s >= 1.0 || s == 0.0);
    double mul = sqrt(-2.0 * log(s) / s);
    r->gauss_next = v * mul;
    r->has_gauss = 1;
    return u * mul * sigma;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline int is_on_core_top(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 2);
}

static inline int idx3(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

static int check_and_prune_support_fast(int *hp, int *btype, const int *b_ids, const BlockSpec *blocks, int nblocks, uint8_t *dist) {
    int bucket[3][MAX_BLOCKS * 2];
    int bcnt[3] = {0, 0, 0};

    for (int i = 0; i < nblocks; i++) {
        int id = b_ids[i];
        if (hp[id] > 0) {
            int z = blocks[i].z;
            if (z == 0 || (z == 2 && (blocks[i].x == 11 || blocks[i].x == 12) && (blocks[i].y == 11 || blocks[i].y == 12))) {
                dist[id] = 0;
                bucket[0][bcnt[0]++] = id;
            }
        }
    }

    static const int dx4[4] = {1, -1, 0, 0};
    static const int dy4[4] = {0, 0, 1, -1};

    for (int d = 0; d <= 2; d++) {
        for (int qi = 0; qi < bcnt[d]; qi++) {
            int id = bucket[d][qi];
            if (dist[id] < d) continue;
            int x = id % GX;
            int y = (id / GX) % GY;
            int z = id / (GX * GY);

            if (z + 1 < GZ) {
                int uid = idx3(x, y, z + 1);
                if (hp[uid] > 0 && dist[uid] > d) {
                    dist[uid] = d;
                    bucket[d][bcnt[d]++] = uid;
                }
            }

            if (d + 1 <= 2) {
                for (int dir = 0; dir < 4; dir++) {
                    int nx = x + dx4[dir];
                    int ny = y + dy4[dir];
                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                        int nid = idx3(nx, ny, z);
                        if (hp[nid] > 0 && dist[nid] > d + 1) {
                            dist[nid] = d + 1;
                            bucket[d + 1][bcnt[d + 1]++] = nid;
                        }
                    }
                }
            }
        }
    }

    int collapsed = 0;
    for (int i = 0; i < nblocks; i++) {
        int id = b_ids[i];
        if (hp[id] > 0 && dist[id] > 2) {
            hp[id] = 0;
            btype[id] = 0;
            collapsed++;
        }
        dist[id] = 255;
    }
    return collapsed;
}
// Returns number of blocks removed by collapse.
// Support rules:
// - Start at ground (z==0) or top of core (x in 11..12, y in 11..12, z==2): 0 steps.
// - Straight up (x, y, z) -> (x, y, z+1): +0 steps.
// - Sideways (x, y, z) -> (x+-1, y, z) or (x, y+-1, z): +1 step.
// - Stands if min steps <= 2.
static int check_and_prune_support(int *hp, int *btype) {
    uint8_t dist[GX * GY * GZ];
    memset(dist, 255, sizeof(dist));

    // 0-1 BFS using 3 buckets (buckets 0, 1, 2)
    int bucket[3][MAX_BLOCKS * 2];
    int bcnt[3] = {0, 0, 0};

    for (int z = 0; z < GZ; z++) {
        if (z != 0 && z != 2) continue;
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int id = idx3(x, y, z);
                if (hp[id] > 0) {
                    if (z == 0 || is_on_core_top(x, y, z)) {
                        dist[id] = 0;
                        bucket[0][bcnt[0]++] = id;
                    }
                }
            }
        }
    }

    static const int dx4[4] = {1, -1, 0, 0};
    static const int dy4[4] = {0, 0, 1, -1};

    for (int d = 0; d <= 2; d++) {
        // Within distance d, first propagate straight up for free (0 cost)!
        for (int qi = 0; qi < bcnt[d]; qi++) {
            int id = bucket[d][qi];
            if (dist[id] < d) continue;
            int x = id % GX;
            int y = (id / GX) % GY;
            int z = id / (GX * GY);

            // Propagate straight up (0 steps)
            if (z + 1 < GZ) {
                int uid = idx3(x, y, z + 1);
                if (hp[uid] > 0 && dist[uid] > d) {
                    dist[uid] = d;
                    bucket[d][bcnt[d]++] = uid;
                }
            }

            // Propagate sideways (+1 step)
            if (d + 1 <= 2) {
                for (int dir = 0; dir < 4; dir++) {
                    int nx = x + dx4[dir];
                    int ny = y + dy4[dir];
                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                        int nid = idx3(nx, ny, z);
                        if (hp[nid] > 0 && dist[nid] > d + 1) {
                            dist[nid] = d + 1;
                            bucket[d + 1][bcnt[d + 1]++] = nid;
                        }
                    }
                }
            }
        }
    }

    int collapsed = 0;
    for (int i = 0; i < GX * GY * GZ; i++) {
        if (hp[i] > 0 && dist[i] > 2) {
            hp[i] = 0;
            btype[i] = 0;
            collapsed++;
        }
    }
    return collapsed;
}

// Validate fort spec; returns 0 if valid, >0 error code otherwise
int validate_fort(const BlockSpec *blocks, int nblocks, int *total_cost_out) {
    if (nblocks < 0 || nblocks > 1000) return 1;
    int hp[GX * GY * GZ];
    int btype[GX * GY * GZ];
    memset(hp, 0, sizeof(hp));
    memset(btype, 0, sizeof(btype));

    int cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return 2; // outside
        if (is_core(x, y, z)) return 3; // inside core
        if (t < 1 || t > 3) return 4; // unknown type
        int id = idx3(x, y, z);
        if (hp[id] > 0) return 5; // duplicate cell
        hp[id] = STRENGTH[t];
        btype[id] = t;
        cost += COST[t];
    }
    if (cost > 1000) return 6; // over budget
    int collapsed = check_and_prune_support(hp, btype);
    if (collapsed > 0) return 7; // unsupported block
    if (total_cost_out) *total_cost_out = cost;
    return 0;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

// Precomputed shot for deterministic paired evaluation across fort designs!
typedef struct {
    int kind; // 0=boulder, 1=firepot, 2=ram
    int damage;
    int ncells;
    int16_t cells[96]; // packed idx3(x,y,z), or -2 for CORE
} PreShot;

typedef struct {
    int nshots;
    PreShot shots[90]; // wave 40 has at most 44 boulders + 40 firepots + 2 rams = 86 shots
} PreWave;

typedef struct {
    PreWave waves[40];
} PreSiege;

static void draw_edge_start(RNG *rng, double *x0, double *y0) {
    int edge = (int)(rng_next(rng) & 3ULL);
    double pos = rng_range(rng, 0.5, 23.5);
    switch (edge) {
        case 0: *x0 = 0.0;  *y0 = pos;  break;
        case 1: *x0 = 24.0; *y0 = pos;  break;
        case 2: *x0 = pos;  *y0 = 0.0;  break;
        case 3: *x0 = pos;  *y0 = 24.0; break;
    }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double h_mid, PreShot *shot) {
    // z(t) = a*t^2 + b*t + c, c=0.5, z(0.5)=h_mid, z(1)=1.0
    double c = 0.5;
    double b = 4.0 * h_mid - 2.5;
    double a = 3.0 - 4.0 * h_mid;
    double disc = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc)) / (2.0 * a); // a < 0, t_end > 1.0

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    double dx = xt - x0;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - x0) / dx;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    double dy = yt - y0;
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - y0) / dy;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= 9; k++) {
        double cc = c - (double)k;
        double d = b * b - 4.0 * a * cc;
        if (d > 0.0) {
            double sd = sqrt(d);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int last_cell = -999;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + tm * dx;
        double ym = y0 + tm * dy;
        double zm = (a * tm + b) * tm + c;
        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        int iz = (int)floor(zm);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY || iz < 0 || iz >= GZ) continue;
        int code = is_core(ix, iy, iz) ? -2 : idx3(ix, iy, iz);
        if (code == last_cell) continue;
        last_cell = code;
        if (ncells < 95) {
            shot->cells[ncells++] = (int16_t)code;
        }
        if (code == -2) break; // stops on core
    }
    shot->ncells = ncells;
}

static void trace_ram(double x0, double y0, double xt, double yt, PreShot *shot) {
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    double dx = xt - x0;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - x0) / dx;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    double dy = yt - y0;
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double t = ((double)k - y0) / dy;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int last_cell = -999;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + tm * dx;
        double ym = y0 + tm * dy;
        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) continue;
        int code = is_core(ix, iy, 0) ? -2 : idx3(ix, iy, 0);
        if (code == last_cell) continue;
        last_cell = code;
        if (ncells < 95) {
            shot->cells[ncells++] = (int16_t)code;
        }
        if (code == -2) break;
    }
    shot->ncells = ncells;
}

PreSiege *generate_sieges(int nsieges, uint64_t base_seed) {
    PreSiege *sieges = (PreSiege *)malloc(sizeof(PreSiege) * nsieges);
    RNG rng;
    rng_seed(&rng, base_seed);

    for (int s = 0; s < nsieges; s++) {
        for (int w = 1; w <= 40; w++) {
            PreWave *pw = &sieges[s].waves[w - 1];
            int nb = 4 + w;
            int nf = (w % 2 == 0) ? w : 0;
            int nr = (w % 3 == 0) ? 2 : 0;
            int n_air = nb + nf;

            for (int i = 0; i < nb; i++) {
                PreShot *sh = &pw->shots[i];
                sh->kind = 0;
                sh->damage = 60 + 6 * w;
                double x0, y0;
                draw_edge_start(&rng, &x0, &y0);
                double xt = 12.0 + rng_normal(&rng, 1.6);
                double yt = 12.0 + rng_normal(&rng, 1.6);
                double h_mid = rng_range(&rng, 3.0, 9.0);
                trace_parabola(x0, y0, xt, yt, h_mid, sh);
            }
            for (int i = 0; i < nf; i++) {
                PreShot *sh = &pw->shots[nb + i];
                sh->kind = 1;
                sh->damage = 0;
                double x0, y0;
                draw_edge_start(&rng, &x0, &y0);
                double xt = 12.0 + rng_normal(&rng, 2.4);
                double yt = 12.0 + rng_normal(&rng, 2.4);
                double h_mid = rng_range(&rng, 3.0, 9.0);
                trace_parabola(x0, y0, xt, yt, h_mid, sh);
            }
            // Shuffle boulders and fire pots
            for (int i = n_air - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                PreShot tmp = pw->shots[i];
                pw->shots[i] = pw->shots[j];
                pw->shots[j] = tmp;
            }
            for (int i = 0; i < nr; i++) {
                PreShot *sh = &pw->shots[n_air + i];
                sh->kind = 2;
                sh->damage = 200 + 20 * w;
                double x0, y0;
                draw_edge_start(&rng, &x0, &y0);
                double xt = rng_range(&rng, 11.1, 12.9);
                double yt = rng_range(&rng, 11.1, 12.9);
                trace_ram(x0, y0, xt, yt, sh);
            }
            pw->nshots = n_air + nr;
        }
    }
    return sieges;
}

void free_sieges(PreSiege *sieges) {
    free(sieges);
}

// Fire BFS order: up, +x, -x, +y, -y, down
static const int fire_dx[6] = {0, 1, -1, 0, 0, 0};
static const int fire_dy[6] = {0, 0, 0, 1, -1, 0};
static const int fire_dz[6] = {1, 0, 0, 0, 0, -1};

int run_one_siege(const BlockSpec *blocks, int nblocks, int init_cost, const PreSiege *siege) {
    int hp[GX * GY * GZ];
    int btype[GX * GY * GZ];
    uint8_t dist[GX * GY * GZ];
    int b_ids[MAX_BLOCKS];
    memset(hp, 0, sizeof(hp));
    memset(btype, 0, sizeof(btype));
    memset(dist, 255, sizeof(dist));

    for (int i = 0; i < nblocks; i++) {
        int id = idx3(blocks[i].x, blocks[i].y, blocks[i].z);
        b_ids[i] = id;
        hp[id] = STRENGTH[blocks[i].type];
        btype[id] = blocks[i].type;
    }

    int coins = 1000 - init_cost;
    int core_hp = 100;

    for (int w = 0; w < 40; w++) {
        const PreWave *pw = &siege->waves[w];
        for (int si = 0; si < pw->nshots; si++) {
            const PreShot *sh = &pw->shots[si];
            if (sh->kind == 0 || sh->kind == 2) {
                int dmg = sh->damage;
                for (int ci = 0; ci < sh->ncells && dmg > 0; ci++) {
                    int code = sh->cells[ci];
                    if (code == -2) {
                        core_hp -= dmg;
                        dmg = 0;
                        if (core_hp <= 0) return w; // w complete waves survived (0-indexed w)
                        break;
                    }
                    if (hp[code] > 0) {
                        if (hp[code] > dmg) {
                            hp[code] -= dmg;
                            dmg = 0;
                            break;
                        } else {
                            dmg -= hp[code];
                            hp[code] = 0;
                            btype[code] = 0;
                            check_and_prune_support_fast(hp, btype, b_ids, blocks, nblocks, dist);
                        }
                    }
                }
            } else {
                // Fire pot
                for (int ci = 0; ci < sh->ncells; ci++) {
                    int code = sh->cells[ci];
                    if (code == -2) break; // hits core -> nothing
                    if (hp[code] > 0) {
                        if (btype[code] == 1) {
                            // Wood! Burn up to 8 connected wood blocks via BFS
                            int q[8];
                            int qh = 0, qt = 0;
                            q[qt++] = code;
                            hp[code] = 0;
                            btype[code] = 0;
                            while (qh < qt) {
                                int cur = q[qh++];
                                if (qt == 8) continue;
                                int cx = cur % GX;
                                int cy = (cur / GX) % GY;
                                int cz = cur / (GX * GY);
                                for (int d = 0; d < 6; d++) {
                                    int nx = cx + fire_dx[d];
                                    int ny = cy + fire_dy[d];
                                    int nz = cz + fire_dz[d];
                                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                                        int nid = idx3(nx, ny, nz);
                                        if (hp[nid] > 0 && btype[nid] == 1) {
                                            hp[nid] = 0;
                                            btype[nid] = 0;
                                            q[qt++] = nid;
                                            if (qt == 8) break;
                                        }
                                    }
                                }
                            }
                            check_and_prune_support_fast(hp, btype, b_ids, blocks, nblocks, dist);
                        }
                        break; // fire pot stops at first block hit regardless of type
                    }
                }
            }
        }

        // Wave w+1 survived! Repair walk (skip after wave 40 since siege ends at 40)
        if (w < 39 && coins > 0) {
            for (int i = 0; i < nblocks; i++) {
                int t = blocks[i].type;
                int c = COST[t];
                if (coins < c) continue;
                int id = b_ids[i];
                if (hp[id] > 0) continue; // still standing (damaged or full) -> not repaired
                int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
                int below_ok = (z == 0) || is_on_core_top(x, y, z) || (hp[idx3(x, y, z - 1)] > 0);
                if (below_ok) {
                    coins -= c;
                    hp[id] = STRENGTH[t];
                    btype[id] = t;
                }
            }
        }
    }
    return 40;
}

double evaluate_fort(const BlockSpec *blocks, int nblocks, const PreSiege *sieges, int nsieges, double *stderr_out) {
    int init_cost = 0;
    int err = validate_fort(blocks, nblocks, &init_cost);
    if (err != 0) return -err;

    double sum = 0.0;
    double sum2 = 0.0;
    for (int s = 0; s < nsieges; s++) {
        int sc = run_one_siege(blocks, nblocks, init_cost, &sieges[s]);
        sum += sc;
        sum2 += (double)sc * (double)sc;
    }
    double mean = sum / nsieges;
    if (stderr_out) {
        double var = (sum2 / nsieges) - mean * mean;
        if (var < 0.0) var = 0.0;
        *stderr_out = sqrt(var / nsieges);
    }
    return mean;
}

// Detailed diagnostics:
// stats_out[0] = mean waves
// stats_out[1] = fraction killed by boulder
// stats_out[2] = fraction killed by ram
// stats_out[3] = mean coins left at death
// stats_out[4] = mean standing HP left on map at death
// stats_out[5] = mean collapses per siege
void diagnose_fort(const BlockSpec *blocks, int nblocks, const PreSiege *sieges, int nsieges, double *stats_out) {
    int init_cost = 0;
    if (validate_fort(blocks, nblocks, &init_cost) != 0) {
        for (int i = 0; i < 6; i++) stats_out[i] = -1.0;
        return;
    }
    double sum_w = 0, killed_b = 0, killed_r = 0, sum_coins = 0, sum_rem_hp = 0, sum_col = 0;

    for (int s = 0; s < nsieges; s++) {
        int hp[GX * GY * GZ];
        int btype[GX * GY * GZ];
        uint8_t dist[GX * GY * GZ];
        int b_ids[MAX_BLOCKS];
        memset(hp, 0, sizeof(hp));
        memset(btype, 0, sizeof(btype));
        memset(dist, 255, sizeof(dist));
        for (int i = 0; i < nblocks; i++) {
            int id = idx3(blocks[i].x, blocks[i].y, blocks[i].z);
            b_ids[i] = id;
            hp[id] = STRENGTH[blocks[i].type];
            btype[id] = blocks[i].type;
        }
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int dead = 0;
        int col_cnt = 0;

        for (int w = 0; w < 40 && !dead; w++) {
            const PreWave *pw = &sieges[s].waves[w];
            for (int si = 0; si < pw->nshots && !dead; si++) {
                const PreShot *sh = &pw->shots[si];
                if (sh->kind == 0 || sh->kind == 2) {
                    int dmg = sh->damage;
                    for (int ci = 0; ci < sh->ncells && dmg > 0; ci++) {
                        int code = sh->cells[ci];
                        if (code == -2) {
                            core_hp -= dmg;
                            dmg = 0;
                            if (core_hp <= 0) {
                                sum_w += w;
                                if (sh->kind == 0) killed_b += 1;
                                else killed_r += 1;
                                dead = 1;
                            }
                            break;
                        }
                        if (hp[code] > 0) {
                            if (hp[code] > dmg) {
                                hp[code] -= dmg;
                                dmg = 0;
                                break;
                            } else {
                                dmg -= hp[code];
                                hp[code] = 0;
                                btype[code] = 0;
                                col_cnt += check_and_prune_support_fast(hp, btype, b_ids, blocks, nblocks, dist);
                            }
                        }
                    }
                } else {
                    for (int ci = 0; ci < sh->ncells; ci++) {
                        int code = sh->cells[ci];
                        if (code == -2) break;
                        if (hp[code] > 0) {
                            if (btype[code] == 1) {
                                int q[8], qh = 0, qt = 0;
                                q[qt++] = code;
                                hp[code] = 0; btype[code] = 0;
                                while (qh < qt) {
                                    int cur = q[qh++];
                                    if (qt == 8) continue;
                                    int cx = cur % GX, cy = (cur / GX) % GY, cz = cur / (GX * GY);
                                    for (int d = 0; d < 6; d++) {
                                        int nx = cx + fire_dx[d], ny = cy + fire_dy[d], nz = cz + fire_dz[d];
                                        if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                                            int nid = idx3(nx, ny, nz);
                                            if (hp[nid] > 0 && btype[nid] == 1) {
                                                hp[nid] = 0; btype[nid] = 0;
                                                q[qt++] = nid;
                                                if (qt == 8) break;
                                            }
                                        }
                                    }
                                }
                                col_cnt += check_and_prune_support_fast(hp, btype, b_ids, blocks, nblocks, dist);
                            }
                            break;
                        }
                    }
                }
            }
            if (!dead && w < 39 && coins > 0) {
                for (int i = 0; i < nblocks; i++) {
                    int t = blocks[i].type, c = COST[t];
                    if (coins < c) continue;
                    int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
                    int id = idx3(x, y, z);
                    if (hp[id] > 0) continue;
                    int below_ok = (z == 0) || is_on_core_top(x, y, z) || (hp[idx3(x, y, z - 1)] > 0);
                    if (below_ok) {
                        coins -= c;
                        hp[id] = STRENGTH[t];
                        btype[id] = t;
                    }
                }
            }
        }
        if (!dead) sum_w += 40;
        sum_coins += coins;
        sum_col += col_cnt;
        long rem = 0;
        for (int i = 0; i < GX * GY * GZ; i++) rem += hp[i];
        sum_rem_hp += rem;
    }
    stats_out[0] = sum_w / nsieges;
    stats_out[1] = killed_b / nsieges;
    stats_out[2] = killed_r / nsieges;
    stats_out[3] = sum_coins / nsieges;
    stats_out[4] = sum_rem_hp / nsieges;
    stats_out[5] = sum_col / nsieges;
}

// Compute cell hit counts for unblocked shots that actually reach the core!
// threat_hits[id]: number of core-threatening boulders/rams passing through cell id
// nonthreat_hits[id]: number of NON-core-threatening boulders passing through cell id
// ram_hits[id]: number of rams passing through cell id
// fire_hits[id]: number of fire pots passing through cell id
void analyze_trajectories(const PreSiege *sieges, int nsieges, int max_wave,
                          int *threat_boulder, int *miss_boulder, int *ram_hits, int *fire_hits) {
    memset(threat_boulder, 0, sizeof(int) * GX * GY * GZ);
    memset(miss_boulder, 0, sizeof(int) * GX * GY * GZ);
    memset(ram_hits, 0, sizeof(int) * GX * GY * GZ);
    memset(fire_hits, 0, sizeof(int) * GX * GY * GZ);

    for (int s = 0; s < nsieges; s++) {
        for (int w = 0; w < max_wave && w < 40; w++) {
            const PreWave *pw = &sieges[s].waves[w];
            for (int si = 0; si < pw->nshots; si++) {
                const PreShot *sh = &pw->shots[si];
                int hits_core = (sh->ncells > 0 && sh->cells[sh->ncells - 1] == -2);
                for (int ci = 0; ci < sh->ncells; ci++) {
                    int code = sh->cells[ci];
                    if (code < 0) continue;
                    if (sh->kind == 0) {
                        if (hits_core) threat_boulder[code]++;
                        else miss_boulder[code]++;
                    } else if (sh->kind == 1) {
                        fire_hits[code]++;
                    } else if (sh->kind == 2) {
                        ram_hits[code]++;
                    }
                }
            }
        }
    }
}
