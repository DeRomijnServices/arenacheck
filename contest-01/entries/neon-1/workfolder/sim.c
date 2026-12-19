#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define GX 24
#define GY 24
#define GZ 10
#define NCELLS (GX * GY * GZ)

#define TYPE_EMPTY 0
#define TYPE_WOOD  1
#define TYPE_STONE 2
#define TYPE_IRON  3
#define TYPE_CORE  4

static const int COST[4] = {0, 1, 3, 14};
static const int MAXHP[4] = {0, 30, 80, 240};

static inline int idx(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

/* xorshift64* PRNG */
typedef struct {
    uint64_t s;
} rng_t;

static inline uint64_t rng_next(rng_t *r) {
    uint64_t x = r->s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    r->s = x;
    return x * 2685821657736338717ULL;
}

static inline double rng_u01(rng_t *r) {
    return (rng_next(r) >> 11) * (1.0 / 9007199254740992.0);
}

static inline double rng_uniform(rng_t *r, double a, double b) {
    return a + (b - a) * rng_u01(r);
}

static inline double rng_normal(rng_t *r) {
    double u1 = rng_u01(r);
    if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_u01(r);
    return sqrt(-2.0 * log(u1)) * cos(6.2831853071795864769 * u2);
}

typedef struct {
    int x, y, z, type;
} block_t;

/* Support check: 0-1 BFS / 3-bucket BFS.
   Returns 1 if any block was removed, 0 otherwise. */
static void check_support(uint8_t *grid_type, int16_t *grid_hp) {
    uint8_t dist[NCELLS];
    memset(dist, 255, sizeof(dist));

    int q0[NCELLS], q1[NCELLS], q2[NCELLS];
    int h0 = 0, t0 = 0, h1 = 0, t1 = 0, h2 = 0, t2 = 0;

    /* Ground z=0 */
    for (int y = 0; y < GY; y++) {
        for (int x = 0; x < GX; x++) {
            int id = idx(x, y, 0);
            if (grid_type[id] >= 1 && grid_type[id] <= 3) {
                dist[id] = 0;
                q0[t0++] = id;
            }
        }
    }
    /* On top of core: x in 11..12, y in 11..12, z = 2 */
    for (int y = 11; y <= 12; y++) {
        for (int x = 11; x <= 12; x++) {
            int id = idx(x, y, 2);
            if (grid_type[id] >= 1 && grid_type[id] <= 3 && dist[id] > 0) {
                dist[id] = 0;
                q0[t0++] = id;
            }
        }
    }

    int *qs[3] = {q0, q1, q2};
    int *hs[3] = {&h0, &h1, &h2};
    int *ts[3] = {&t0, &t1, &t2};

    for (int d = 0; d <= 2; d++) {
        while (*hs[d] < *ts[d]) {
            int id = qs[d][(*hs[d])++];
            if (dist[id] < d) continue;
            int z = id / (GX * GY);
            int rem = id % (GX * GY);
            int y = rem / GX;
            int x = rem % GX;

            /* Up: cost 0 */
            if (z + 1 < GZ) {
                int nid = id + GX * GY;
                if (grid_type[nid] >= 1 && grid_type[nid] <= 3 && dist[nid] > d) {
                    dist[nid] = d;
                    qs[d][(*ts[d])++] = nid;
                }
            }
            /* Sideways: cost 1 */
            if (d < 2) {
                int nd = d + 1;
                if (x + 1 < GX) {
                    int nid = id + 1;
                    if (grid_type[nid] >= 1 && grid_type[nid] <= 3 && dist[nid] > nd) {
                        dist[nid] = nd;
                        qs[nd][(*ts[nd])++] = nid;
                    }
                }
                if (x - 1 >= 0) {
                    int nid = id - 1;
                    if (grid_type[nid] >= 1 && grid_type[nid] <= 3 && dist[nid] > nd) {
                        dist[nid] = nd;
                        qs[nd][(*ts[nd])++] = nid;
                    }
                }
                if (y + 1 < GY) {
                    int nid = id + GX;
                    if (grid_type[nid] >= 1 && grid_type[nid] <= 3 && dist[nid] > nd) {
                        dist[nid] = nd;
                        qs[nd][(*ts[nd])++] = nid;
                    }
                }
                if (y - 1 >= 0) {
                    int nid = id - GX;
                    if (grid_type[nid] >= 1 && grid_type[nid] <= 3 && dist[nid] > nd) {
                        dist[nid] = nd;
                        qs[nd][(*ts[nd])++] = nid;
                    }
                }
            }
        }
    }

    for (int id = 0; id < NCELLS; id++) {
        if (grid_type[id] >= 1 && grid_type[id] <= 3 && dist[id] > 2) {
            grid_type[id] = TYPE_EMPTY;
            grid_hp[id] = 0;
        }
    }
}

int validate_fort(const block_t *blocks, int nblocks) {
    uint8_t grid_type[NCELLS];
    int16_t grid_hp[NCELLS];
    memset(grid_type, 0, sizeof(grid_type));
    memset(grid_hp, 0, sizeof(grid_hp));
    int cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return -1;
        if (is_core(x, y, z)) return -2;
        if (t < 1 || t > 3) return -3;
        int id = idx(x, y, z);
        if (grid_type[id] != 0) return -4;
        grid_type[id] = (uint8_t)t;
        grid_hp[id] = (int16_t)MAXHP[t];
        cost += COST[t];
    }
    if (cost > 1000) return -5;
    check_support(grid_type, grid_hp);
    for (int i = 0; i < nblocks; i++) {
        int id = idx(blocks[i].x, blocks[i].y, blocks[i].z);
        if (grid_type[id] == 0) return -6;
    }
    return cost;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

/* Precompute a parabola's sequence of grid cells (exact plane crossings) */
static int trace_parabola(double sx, double sy, double tx, double ty, double h, int *cells_out, int max_cells) {
    double a = 3.0 - 4.0 * h;
    double b = 4.0 * h - 2.5;
    double c = 0.5;
    double disc = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc)) / (2.0 * a); /* a < 0, so (-b - sqrt)/(2a) > 1 */

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    double dx = tx - sx;
    double dy = ty - sy;

    if (fabs(dx) > 1e-12) {
        double x0 = sx, x1 = sx + t_end * dx;
        int lo = (int)floor(fmin(x0, x1));
        int hi = (int)ceil(fmax(x0, x1));
        if (lo < 0) lo = 0;
        if (hi > GX) hi = GX;
        for (int xi = lo; xi <= hi; xi++) {
            double t = (xi - sx) / dx;
            if (t > 0.0 && t < t_end && nt < 128) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        double y0 = sy, y1 = sy + t_end * dy;
        int lo = (int)floor(fmin(y0, y1));
        int hi = (int)ceil(fmax(y0, y1));
        if (lo < 0) lo = 0;
        if (hi > GY) hi = GY;
        for (int yi = lo; yi <= hi; yi++) {
            double t = (yi - sy) / dy;
            if (t > 0.0 && t < t_end && nt < 128) ts[nt++] = t;
        }
    }
    for (int zi = 1; zi <= GZ; zi++) {
        double d2 = b * b - 4.0 * a * (c - zi);
        if (d2 > 0.0) {
            double s = sqrt(d2);
            double t1 = (-b + s) / (2.0 * a);
            double t2 = (-b - s) / (2.0 * a);
            if (t1 > 0.0 && t1 < t_end && nt < 128) ts[nt++] = t1;
            if (t2 > 0.0 && t2 < t_end && nt < 128) ts[nt++] = t2;
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int prev = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double x = sx + tm * dx;
        double y = sy + tm * dy;
        double z = (a * tm + b) * tm + c;
        int ix = (int)floor(x);
        int iy = (int)floor(y);
        int iz = (int)floor(z);
        if (ix >= 0 && ix < GX && iy >= 0 && iy < GY && iz >= 0 && iz < GZ) {
            int id = idx(ix, iy, iz);
            if (id != prev && ncells < max_cells) {
                cells_out[ncells++] = id;
                prev = id;
            }
        }
    }
    return ncells;
}

static int trace_ram(double sx, double sy, double tx, double ty, int *cells_out, int max_cells) {
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    double dx = tx - sx;
    double dy = ty - sy;

    if (fabs(dx) > 1e-12) {
        int lo = (int)floor(fmin(sx, tx));
        int hi = (int)ceil(fmax(sx, tx));
        if (lo < 0) lo = 0;
        if (hi > GX) hi = GX;
        for (int xi = lo; xi <= hi; xi++) {
            double t = (xi - sx) / dx;
            if (t > 0.0 && t < 1.0 && nt < 64) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        int lo = (int)floor(fmin(sy, ty));
        int hi = (int)ceil(fmax(sy, ty));
        if (lo < 0) lo = 0;
        if (hi > GY) hi = GY;
        for (int yi = lo; yi <= hi; yi++) {
            double t = (yi - sy) / dy;
            if (t > 0.0 && t < 1.0 && nt < 64) ts[nt++] = t;
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int prev = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)floor(sx + tm * dx);
        int iy = (int)floor(sy + tm * dy);
        if (ix >= 0 && ix < GX && iy >= 0 && iy < GY) {
            int id = idx(ix, iy, 0);
            if (id != prev && ncells < max_cells) {
                cells_out[ncells++] = id;
                prev = id;
            }
        }
    }
    return ncells;
}

static void random_edge_point(rng_t *r, double *sx, double *sy) {
    int edge = (int)(rng_next(r) & 3);
    double p = rng_uniform(r, 0.5, 23.5);
    if (edge == 0)      { *sx = 0.0;  *sy = p; }
    else if (edge == 1) { *sx = 24.0; *sy = p; }
    else if (edge == 2) { *sx = p;    *sy = 0.0; }
    else                { *sx = p;    *sy = 24.0; }
}

/* Pre-generated siege data so all candidate forts face the EXACT same sieges! */
#define MAX_SHOTS_PER_SIEGE 1600
#define MAX_CELLS_PER_SHOT 64

typedef struct {
    uint8_t kind; /* 0 = boulder, 1 = fire, 2 = ram */
    uint8_t wave;
    int16_t dmg;
    uint8_t ncells;
    uint16_t cells[MAX_CELLS_PER_SHOT];
} shot_t;

typedef struct {
    int wave_start[42]; /* shot index where wave w starts (1..40), wave_start[41] = total */
    shot_t shots[MAX_SHOTS_PER_SIEGE];
} siege_t;

siege_t *generate_sieges(int nsieges, uint64_t seed) {
    siege_t *sieges = (siege_t *)calloc((size_t)nsieges, sizeof(siege_t));
    rng_t r = { seed ? seed : 123456789ULL };

    for (int s = 0; s < nsieges; s++) {
        siege_t *sg = &sieges[s];
        int nshots = 0;
        for (int w = 1; w <= 40; w++) {
            sg->wave_start[w] = nshots;
            int nb = 4 + w;
            int nf = (w % 2 == 0) ? w : 0;
            int ntot = nb + nf;

            /* Create array of kinds and Fisher-Yates shuffle */
            uint8_t kinds[128];
            for (int i = 0; i < nb; i++) kinds[i] = 0;
            for (int i = 0; i < nf; i++) kinds[nb + i] = 1;
            for (int i = ntot - 1; i > 0; i--) {
                int j = (int)(rng_next(&r) % (uint64_t)(i + 1));
                uint8_t tmp = kinds[i]; kinds[i] = kinds[j]; kinds[j] = tmp;
            }

            for (int i = 0; i < ntot; i++) {
                double sx, sy;
                random_edge_point(&r, &sx, &sy);
                double sigma = (kinds[i] == 0) ? 1.6 : 2.4;
                double tx = 12.0 + rng_normal(&r) * sigma;
                double ty = 12.0 + rng_normal(&r) * sigma;
                double h = rng_uniform(&r, 3.0, 9.0);

                int tmp_cells[MAX_CELLS_PER_SHOT];
                int nc = trace_parabola(sx, sy, tx, ty, h, tmp_cells, MAX_CELLS_PER_SHOT);
                shot_t *sh = &sg->shots[nshots++];
                sh->kind = kinds[i];
                sh->wave = (uint8_t)w;
                sh->dmg = (int16_t)((kinds[i] == 0) ? (60 + 6 * w) : 0);
                sh->ncells = (uint8_t)nc;
                for (int k = 0; k < nc; k++) sh->cells[k] = (uint16_t)tmp_cells[k];
            }

            if (w % 3 == 0) {
                for (int i = 0; i < 2; i++) {
                    double sx, sy;
                    random_edge_point(&r, &sx, &sy);
                    double tx = rng_uniform(&r, 11.1, 12.9);
                    double ty = rng_uniform(&r, 11.1, 12.9);
                    int tmp_cells[MAX_CELLS_PER_SHOT];
                    int nc = trace_ram(sx, sy, tx, ty, tmp_cells, MAX_CELLS_PER_SHOT);
                    shot_t *sh = &sg->shots[nshots++];
                    sh->kind = 2;
                    sh->wave = (uint8_t)w;
                    sh->dmg = (int16_t)(200 + 20 * w);
                    sh->ncells = (uint8_t)nc;
                    for (int k = 0; k < nc; k++) sh->cells[k] = (uint16_t)tmp_cells[k];
                }
            }
        }
        sg->wave_start[41] = nshots;
    }
    return sieges;
}

void free_sieges(siege_t *sieges) {
    free(sieges);
}

static void run_fire(uint8_t *grid_type, int16_t *grid_hp, int start_id) {
    int q[16];
    int head = 0, tail = 0;
    q[tail++] = start_id;
    grid_type[start_id] = TYPE_EMPTY;
    grid_hp[start_id] = 0;
    int burned = 1;

    /* Order: up, +x, -x, +y, -y, down */
    while (head < tail && burned < 8) {
        int id = q[head++];
        int z = id / (GX * GY);
        int rem = id % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;

        int nbs[6];
        int nn = 0;
        if (z + 1 < GZ) nbs[nn++] = id + GX * GY;
        if (x + 1 < GX) nbs[nn++] = id + 1;
        if (x - 1 >= 0) nbs[nn++] = id - 1;
        if (y + 1 < GY) nbs[nn++] = id + GX;
        if (y - 1 >= 0) nbs[nn++] = id - GX;
        if (z - 1 >= 0) nbs[nn++] = id - GX * GY;

        for (int i = 0; i < nn && burned < 8; i++) {
            int nid = nbs[i];
            if (grid_type[nid] == TYPE_WOOD) {
                grid_type[nid] = TYPE_EMPTY;
                grid_hp[nid] = 0;
                q[tail++] = nid;
                burned++;
            }
        }
    }
}

/* Simulate one siege and return waves survived (0..40) */
int simulate_one(const siege_t *sg, const block_t *blocks, int nblocks, int init_cost, int *cause_out) {
    uint8_t grid_type[NCELLS];
    int16_t grid_hp[NCELLS];
    memset(grid_type, 0, sizeof(grid_type));
    memset(grid_hp, 0, sizeof(grid_hp));

    /* Place core */
    for (int z = 0; z <= 1; z++)
        for (int y = 11; y <= 12; y++)
            for (int x = 11; x <= 12; x++)
                grid_type[idx(x, y, z)] = TYPE_CORE;

    for (int i = 0; i < nblocks; i++) {
        int id = idx(blocks[i].x, blocks[i].y, blocks[i].z);
        grid_type[id] = (uint8_t)blocks[i].type;
        grid_hp[id] = (int16_t)MAXHP[blocks[i].type];
    }

    int core_hp = 100;
    int coins = 1000 - init_cost;
    int last_cause = 0;

    for (int w = 1; w <= 40; w++) {
        int s0 = sg->wave_start[w];
        int s1 = sg->wave_start[w + 1];
        for (int si = s0; si < s1; si++) {
            const shot_t *sh = &sg->shots[si];
            if (sh->kind == 1) {
                /* Fire pot */
                for (int k = 0; k < sh->ncells; k++) {
                    int id = sh->cells[k];
                    uint8_t t = grid_type[id];
                    if (t != TYPE_EMPTY) {
                        if (t == TYPE_WOOD) {
                            run_fire(grid_type, grid_hp, id);
                            check_support(grid_type, grid_hp);
                        }
                        break;
                    }
                }
            } else {
                /* Boulder (0) or Ram (2) */
                int dmg = sh->dmg;
                for (int k = 0; k < sh->ncells && dmg > 0; k++) {
                    int id = sh->cells[k];
                    uint8_t t = grid_type[id];
                    if (t == TYPE_EMPTY) continue;
                    if (t == TYPE_CORE) {
                        core_hp -= dmg;
                        last_cause = (sh->kind == 2) ? 2 : 1;
                        dmg = 0;
                        break;
                    }
                    if (dmg >= grid_hp[id]) {
                        dmg -= grid_hp[id];
                        grid_type[id] = TYPE_EMPTY;
                        grid_hp[id] = 0;
                        check_support(grid_type, grid_hp);
                    } else {
                        grid_hp[id] -= (int16_t)dmg;
                        dmg = 0;
                    }
                }
                if (core_hp <= 0) {
                    if (cause_out) *cause_out = last_cause;
                    return w - 1;
                }
            }
        }

        /* Repair phase after wave w */
        if (coins > 0) {
            for (int i = 0; i < nblocks; i++) {
                int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
                int id = idx(x, y, z);
                if (grid_type[id] != TYPE_EMPTY) continue;
                int c = COST[blocks[i].type];
                if (coins < c) continue;
                /* Directly below must be ground, core, or standing block */
                if (z == 0 || grid_type[id - GX * GY] != TYPE_EMPTY) {
                    grid_type[id] = (uint8_t)blocks[i].type;
                    grid_hp[id] = (int16_t)MAXHP[blocks[i].type];
                    coins -= c;
                    if (coins == 0) break;
                }
            }
        }
    }
    if (cause_out) *cause_out = 0;
    return 40;
}

double evaluate_fort(const siege_t *sieges, int nsieges, const block_t *blocks, int nblocks,
                     int *scores_out, int *boulder_deaths, int *ram_deaths) {
    int cost = validate_fort(blocks, nblocks);
    if (cost < 0) return (double)cost;

    long long total = 0;
    int bd = 0, rd = 0;
    for (int s = 0; s < nsieges; s++) {
        int cause = 0;
        int sc = simulate_one(&sieges[s], blocks, nblocks, cost, &cause);
        total += sc;
        if (scores_out) scores_out[s] = sc;
        if (cause == 1) bd++;
        else if (cause == 2) rd++;
    }
    if (boulder_deaths) *boulder_deaths = bd;
    if (ram_deaths) *ram_deaths = rd;
    return (double)total / (double)nsieges;
}
