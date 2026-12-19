#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define GX 24
#define GY 24
#define GZ 10
#define NCELLS (GX * GY * GZ)

#define EMPTY 0
#define WOOD  1
#define STONE 2
#define IRON  3

static const int COST[4] = {0, 1, 3, 14};
static const int STRENGTH[4] = {0, 30, 80, 240};

typedef struct {
    int x, y, z, type;
} BlockSpec;

static inline int idx(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline int on_core_top(int x, int y, int z) {
    return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12);
}

/* Fast xoshiro256** PRNG */
typedef struct {
    uint64_t s[4];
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
    for (int i = 0; i < 4; i++) {
        seed += 0x9e3779b97f4a7c15ULL;
        uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        r->s[i] = z ^ (z >> 31);
    }
}

static inline double rng_uniform01(RNG *r) {
    return (rng_next(r) >> 11) * 0x1.0p-53;
}

static inline double rng_uniform(RNG *r, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform01(r);
}

static double rng_normal(RNG *r, double sigma) {
    double u1 = rng_uniform01(r);
    if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_uniform01(r);
    return sigma * sqrt(-2.0 * log(u1)) * cos(6.28318530717958647692 * u2);
}

/* Support check: 0-1 BFS using bucket queues for dist 0, 1, 2 */
static void enforce_support(uint8_t *btype, int16_t *bhp, int *active_cells, int *n_active) {
    uint8_t dist[NCELLS];
    memset(dist, 255, sizeof(dist));

    int q0[NCELLS], q1[NCELLS], q2[NCELLS];
    int n0 = 0, n1 = 0, n2 = 0;

    int count = *n_active;
    for (int i = 0; i < count; i++) {
        int c = active_cells[i];
        if (bhp[c] <= 0) continue;
        int z = c / (GX * GY);
        int rem = c % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z == 0 || on_core_top(x, y, z)) {
            dist[c] = 0;
            q0[n0++] = c;
        }
    }

    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    /* Process bucket 0 */
    for (int i = 0; i < n0; i++) {
        int c = q0[i];
        int z = c / (GX * GY);
        int rem = c % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z + 1 < GZ) {
            int cu = c + GX * GY;
            if (bhp[cu] > 0 && dist[cu] > 0) {
                dist[cu] = 0;
                q0[n0++] = cu;
            }
        }
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                int cn = idx(nx, ny, z);
                if (bhp[cn] > 0 && dist[cn] > 1) {
                    dist[cn] = 1;
                    q1[n1++] = cn;
                }
            }
        }
    }

    /* Process bucket 1 */
    for (int i = 0; i < n1; i++) {
        int c = q1[i];
        if (dist[c] != 1) continue;
        int z = c / (GX * GY);
        int rem = c % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z + 1 < GZ) {
            int cu = c + GX * GY;
            if (bhp[cu] > 0 && dist[cu] > 1) {
                dist[cu] = 1;
                q1[n1++] = cu;
            }
        }
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                int cn = idx(nx, ny, z);
                if (bhp[cn] > 0 && dist[cn] > 2) {
                    dist[cn] = 2;
                    q2[n2++] = cn;
                }
            }
        }
    }

    /* Process bucket 2 (vertical propagation only!) */
    for (int i = 0; i < n2; i++) {
        int c = q2[i];
        if (dist[c] != 2) continue;
        int z = c / (GX * GY);
        if (z + 1 < GZ) {
            int cu = c + GX * GY;
            if (bhp[cu] > 0 && dist[cu] > 2) {
                dist[cu] = 2;
                q2[n2++] = cu;
            }
        }
    }

    /* Remove unsupported blocks and compact active_cells */
    int new_count = 0;
    for (int i = 0; i < count; i++) {
        int c = active_cells[i];
        if (bhp[c] <= 0) continue;
        if (dist[c] > 2) {
            bhp[c] = 0;
            btype[c] = EMPTY;
        } else {
            active_cells[new_count++] = c;
        }
    }
    *n_active = new_count;
}

/* Validate design: returns 0 if valid, >0 error code otherwise */
int validate_fort(const BlockSpec *blocks, int n_blocks, int *out_cost) {
    uint8_t btype[NCELLS];
    int16_t bhp[NCELLS];
    int active[NCELLS];
    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));

    int total_cost = 0;
    int n_active = 0;
    for (int i = 0; i < n_blocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return 1;
        if (is_core(x, y, z)) return 2;
        if (t < 1 || t > 3) return 3;
        int c = idx(x, y, z);
        if (bhp[c] > 0) return 4; /* duplicate */
        btype[c] = (uint8_t)t;
        bhp[c] = (int16_t)STRENGTH[t];
        active[n_active++] = c;
        total_cost += COST[t];
    }
    *out_cost = total_cost;
    if (total_cost > 1000) return 5;

    int before = n_active;
    enforce_support(btype, bhp, active, &n_active);
    if (n_active != before) return 6; /* unsupported block */
    return 0;
}

static void sort_doubles(double *arr, int n) {
    for (int i = 1; i < n; i++) {
        double v = arr[i];
        int j = i - 1;
        while (j >= 0 && arr[j] > v) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = v;
    }
}

static void random_edge_point(RNG *rng, double *x0, double *y0) {
    int edge = (int)(rng_next(rng) & 3ULL);
    double p = rng_uniform(rng, 0.5, 23.5);
    if (edge == 0) { *x0 = 0.0; *y0 = p; }
    else if (edge == 1) { *x0 = 24.0; *y0 = p; }
    else if (edge == 2) { *x0 = p; *y0 = 0.0; }
    else { *x0 = p; *y0 = 24.0; }
}

static int trace_parabola(double x0, double y0, double tx, double ty, double h_mid, int *cells_out) {
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    double t_end = (-b - sqrt(b * b - 4.0 * a * c)) / (2.0 * a);

    double ts[96];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    double dx = tx - x0;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = (k - x0) / dx;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    double dy = ty - y0;
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = (k - y0) / dy;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    for (int k = 1; k < GZ; k++) {
        double disc = b * b - 4.0 * a * (c - (double)k);
        if (disc > 0.0) {
            double s = sqrt(disc);
            double t1 = (-b + s) / (2.0 * a);
            double t2 = (-b - s) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }

    sort_doubles(ts, nt);

    int ncells = 0;
    int prev_cell = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)floor(x0 + tm * dx);
        int iy = (int)floor(y0 + tm * dy);
        int iz = (int)floor((a * tm + b) * tm + c);
        if (ix >= 0 && ix < GX && iy >= 0 && iy < GY && iz >= 0 && iz < GZ) {
            int cell = idx(ix, iy, iz);
            if (cell != prev_cell) {
                cells_out[ncells++] = cell;
                prev_cell = cell;
            }
        }
    }
    return ncells;
}

static int trace_ram(double x0, double y0, double tx, double ty, int *cells_out) {
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    double dx = tx - x0;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = (k - x0) / dx;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    double dy = ty - y0;
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = (k - y0) / dy;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }

    sort_doubles(ts, nt);

    int ncells = 0;
    int prev_cell = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)floor(x0 + tm * dx);
        int iy = (int)floor(y0 + tm * dy);
        if (ix >= 0 && ix < GX && iy >= 0 && iy < GY) {
            int cell = idx(ix, iy, 0);
            if (cell != prev_cell) {
                cells_out[ncells++] = cell;
                prev_cell = cell;
            }
        }
    }
    return ncells;
}

/* Pre-generated siege events for ultra-fast deterministic paired evaluations! */
typedef struct {
    int type; /* 0 = boulder, 1 = firepot, 2 = ram */
    int dmg;
    int ncells;
    int cells[96];
} Shot;

typedef struct {
    int nshots[41];
    Shot shots[41][90];
} Siege;

void generate_sieges(Siege *sieges, int n_sieges, uint64_t base_seed) {
    RNG rng;
    rng_seed(&rng, base_seed);

    for (int s = 0; s < n_sieges; s++) {
        for (int w = 1; w <= 40; w++) {
            int nb = 4 + w;
            int nf = (w % 2 == 0) ? w : 0;
            int nr = (w % 3 == 0) ? 2 : 0;
            int n_air = nb + nf;

            int kinds[90];
            for (int i = 0; i < nb; i++) kinds[i] = 0;
            for (int i = 0; i < nf; i++) kinds[nb + i] = 1;

            /* Fisher-Yates shuffle */
            for (int i = n_air - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                int tmp = kinds[i];
                kinds[i] = kinds[j];
                kinds[j] = tmp;
            }

            int total = 0;
            for (int i = 0; i < n_air; i++) {
                Shot *sh = &sieges[s].shots[w][total++];
                sh->type = kinds[i];
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double sigma = (kinds[i] == 0) ? 1.6 : 2.4;
                double tx = 12.0 + rng_normal(&rng, sigma);
                double ty = 12.0 + rng_normal(&rng, sigma);
                double h_mid = rng_uniform(&rng, 3.0, 9.0);
                sh->dmg = (kinds[i] == 0) ? (60 + 6 * w) : 0;
                sh->ncells = trace_parabola(x0, y0, tx, ty, h_mid, sh->cells);
            }

            for (int i = 0; i < nr; i++) {
                Shot *sh = &sieges[s].shots[w][total++];
                sh->type = 2;
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double tx = rng_uniform(&rng, 11.1, 12.9);
                double ty = rng_uniform(&rng, 11.1, 12.9);
                sh->dmg = 200 + 20 * w;
                sh->ncells = trace_ram(x0, y0, tx, ty, sh->cells);
            }
            sieges[s].nshots[w] = total;
        }
    }
}

Siege *alloc_sieges(int n_sieges, uint64_t seed) {
    Siege *s = (Siege *)malloc(sizeof(Siege) * (size_t)n_sieges);
    if (s) generate_sieges(s, n_sieges, seed);
    return s;
}

void free_sieges(Siege *s) {
    free(s);
}

static int run_one_siege(const BlockSpec *blocks, int n_blocks, int initial_cost, const Siege *siege) {
    uint8_t btype[NCELLS];
    int16_t bhp[NCELLS];
    int active[NCELLS];
    uint8_t in_active[NCELLS];
    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));

    int n_active = 0;
    for (int i = 0; i < n_blocks; i++) {
        int c = idx(blocks[i].x, blocks[i].y, blocks[i].z);
        btype[c] = (uint8_t)blocks[i].type;
        bhp[c] = (int16_t)STRENGTH[blocks[i].type];
        active[n_active++] = c;
    }

    int coins = 1000 - initial_cost;
    int core_hp = 100;

    /* Fire BFS neighbour order: up, +x, -x, +y, -y, down */
    const int fdx[6] = {0, 1, -1, 0, 0, 0};
    const int fdy[6] = {0, 0, 0, 1, -1, 0};
    const int fdz[6] = {1, 0, 0, 0, 0, -1};

    for (int w = 1; w <= 40; w++) {
        int ns = siege->nshots[w];
        for (int si = 0; si < ns; si++) {
            const Shot *sh = &siege->shots[w][si];
            if (sh->type == 0 || sh->type == 2) {
                /* Boulder or Ram */
                int dmg = sh->dmg;
                for (int ci = 0; ci < sh->ncells && dmg > 0; ci++) {
                    int c = sh->cells[ci];
                    int z = c / (GX * GY);
                    int rem = c % (GX * GY);
                    int y = rem / GX;
                    int x = rem % GX;
                    if (is_core(x, y, z)) {
                        core_hp -= dmg;
                        if (core_hp <= 0) return w - 1;
                        break;
                    }
                    if (bhp[c] > 0) {
                        if (bhp[c] > dmg) {
                            bhp[c] -= (int16_t)dmg;
                            dmg = 0;
                            break;
                        } else {
                            dmg -= bhp[c];
                            bhp[c] = 0;
                            btype[c] = EMPTY;
                            enforce_support(btype, bhp, active, &n_active);
                        }
                    }
                }
            } else {
                /* Fire pot */
                for (int ci = 0; ci < sh->ncells; ci++) {
                    int c = sh->cells[ci];
                    int z = c / (GX * GY);
                    int rem = c % (GX * GY);
                    int y = rem / GX;
                    int x = rem % GX;
                    if (is_core(x, y, z)) {
                        break;
                    }
                    if (bhp[c] > 0) {
                        if (btype[c] == WOOD) {
                            int burned[8];
                            int nb_burned = 0;
                            burned[nb_burned++] = c;
                            btype[c] = EMPTY; /* mark visited/burned immediately */
                            bhp[c] = 0;

                            int qh = 0;
                            while (qh < nb_burned && nb_burned < 8) {
                                int cur = burned[qh++];
                                int cz = cur / (GX * GY);
                                int crem = cur % (GX * GY);
                                int cy = crem / GX;
                                int cx = crem % GX;
                                for (int d = 0; d < 6; d++) {
                                    int nx = cx + fdx[d], ny = cy + fdy[d], nz = cz + fdz[d];
                                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                                        int cn = idx(nx, ny, nz);
                                        if (bhp[cn] > 0 && btype[cn] == WOOD) {
                                            btype[cn] = EMPTY;
                                            bhp[cn] = 0;
                                            burned[nb_burned++] = cn;
                                            if (nb_burned == 8) break;
                                        }
                                    }
                                }
                            }
                            enforce_support(btype, bhp, active, &n_active);
                        }
                        break; /* Only first block on path matters! */
                    }
                }
            }
        }

        /* End of wave repair pass */
        if (coins > 0) {
            memset(in_active, 0, sizeof(in_active));
            for (int i = 0; i < n_active; i++) {
                if (bhp[active[i]] > 0) in_active[active[i]] = 1;
            }
            for (int i = 0; i < n_blocks; i++) {
                int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
                int c = idx(x, y, z);
                if (bhp[c] > 0) continue; /* still stands */
                int cost = COST[t];
                if (coins < cost) continue;
                int supported_below = (z == 0) || on_core_top(x, y, z) || (bhp[idx(x, y, z - 1)] > 0);
                if (supported_below) {
                    coins -= cost;
                    btype[c] = (uint8_t)t;
                    bhp[c] = (int16_t)STRENGTH[t];
                    if (!in_active[c]) {
                        active[n_active++] = c;
                        in_active[c] = 1;
                    }
                    if (coins == 0) break;
                }
            }
        }
    }
    return 40;
}

typedef struct {
    int wave;
    int coins_left;
    int killed_by_ram; /* 1 if ram, 0 if boulder */
    int prev_z;        /* z of cell right before entering core (0, 1, or 2) */
} DeathInfo;

static int run_one_siege_diag(const BlockSpec *blocks, int n_blocks, int initial_cost, const Siege *siege, DeathInfo *di) {
    uint8_t btype[NCELLS];
    int16_t bhp[NCELLS];
    int active[NCELLS];
    uint8_t in_active[NCELLS];
    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));

    int n_active = 0;
    for (int i = 0; i < n_blocks; i++) {
        int c = idx(blocks[i].x, blocks[i].y, blocks[i].z);
        btype[c] = (uint8_t)blocks[i].type;
        bhp[c] = (int16_t)STRENGTH[blocks[i].type];
        active[n_active++] = c;
    }

    int coins = 1000 - initial_cost;
    int core_hp = 100;
    const int fdx[6] = {0, 1, -1, 0, 0, 0};
    const int fdy[6] = {0, 0, 0, 1, -1, 0};
    const int fdz[6] = {1, 0, 0, 0, 0, -1};

    for (int w = 1; w <= 40; w++) {
        int ns = siege->nshots[w];
        for (int si = 0; si < ns; si++) {
            const Shot *sh = &siege->shots[w][si];
            if (sh->type == 0 || sh->type == 2) {
                int dmg = sh->dmg;
                int last_z = 0;
                for (int ci = 0; ci < sh->ncells && dmg > 0; ci++) {
                    int c = sh->cells[ci];
                    int z = c / (GX * GY);
                    int rem = c % (GX * GY);
                    int y = rem / GX;
                    int x = rem % GX;
                    if (is_core(x, y, z)) {
                        core_hp -= dmg;
                        if (core_hp <= 0) {
                            if (di) {
                                di->wave = w - 1;
                                di->coins_left = coins;
                                di->killed_by_ram = (sh->type == 2) ? 1 : 0;
                                di->prev_z = last_z;
                            }
                            return w - 1;
                        }
                        break;
                    }
                    last_z = z;
                    if (bhp[c] > 0) {
                        if (bhp[c] > dmg) {
                            bhp[c] -= (int16_t)dmg;
                            dmg = 0;
                            break;
                        } else {
                            dmg -= bhp[c];
                            bhp[c] = 0;
                            btype[c] = EMPTY;
                            enforce_support(btype, bhp, active, &n_active);
                        }
                    }
                }
            } else {
                for (int ci = 0; ci < sh->ncells; ci++) {
                    int c = sh->cells[ci];
                    int z = c / (GX * GY);
                    int rem = c % (GX * GY);
                    int y = rem / GX;
                    int x = rem % GX;
                    if (is_core(x, y, z)) break;
                    if (bhp[c] > 0) {
                        if (btype[c] == WOOD) {
                            int burned[8];
                            int nb_burned = 0;
                            burned[nb_burned++] = c;
                            btype[c] = EMPTY;
                            bhp[c] = 0;
                            int qh = 0;
                            while (qh < nb_burned && nb_burned < 8) {
                                int cur = burned[qh++];
                                int cz = cur / (GX * GY);
                                int crem = cur % (GX * GY);
                                int cy = crem / GX;
                                int cx = crem % GX;
                                for (int d = 0; d < 6; d++) {
                                    int nx = cx + fdx[d], ny = cy + fdy[d], nz = cz + fdz[d];
                                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                                        int cn = idx(nx, ny, nz);
                                        if (bhp[cn] > 0 && btype[cn] == WOOD) {
                                            btype[cn] = EMPTY;
                                            bhp[cn] = 0;
                                            burned[nb_burned++] = cn;
                                            if (nb_burned == 8) break;
                                        }
                                    }
                                }
                            }
                            enforce_support(btype, bhp, active, &n_active);
                        }
                        break;
                    }
                }
            }
        }
        if (coins > 0) {
            memset(in_active, 0, sizeof(in_active));
            for (int i = 0; i < n_active; i++) {
                if (bhp[active[i]] > 0) in_active[active[i]] = 1;
            }
            for (int i = 0; i < n_blocks; i++) {
                int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
                int c = idx(x, y, z);
                if (bhp[c] > 0) continue;
                int cost = COST[t];
                if (coins < cost) continue;
                int supported_below = (z == 0) || on_core_top(x, y, z) || (bhp[idx(x, y, z - 1)] > 0);
                if (supported_below) {
                    coins -= cost;
                    btype[c] = (uint8_t)t;
                    bhp[c] = (int16_t)STRENGTH[t];
                    if (!in_active[c]) {
                        active[n_active++] = c;
                        in_active[c] = 1;
                    }
                    if (coins == 0) break;
                }
            }
        }
    }
    if (di) { di->wave = 40; di->coins_left = coins; di->killed_by_ram = -1; di->prev_z = -1; }
    return 40;
}

double diagnose_fort(const BlockSpec *blocks, int n_blocks, const Siege *sieges, int n_sieges, DeathInfo *out_info) {
    int initial_cost = 0;
    int err = validate_fort(blocks, n_blocks, &initial_cost);
    if (err != 0) return -err;
    long total = 0;
    for (int s = 0; s < n_sieges; s++) {
        total += run_one_siege_diag(blocks, n_blocks, initial_cost, &sieges[s], &out_info[s]);
    }
    return (double)total / (double)n_sieges;
}

double evaluate_fort(const BlockSpec *blocks, int n_blocks, const Siege *sieges, int n_sieges, int *scores_out) {
    int initial_cost = 0;
    int err = validate_fort(blocks, n_blocks, &initial_cost);
    if (err != 0) return -err;

    long total = 0;
    for (int s = 0; s < n_sieges; s++) {
        int sc = run_one_siege(blocks, n_blocks, initial_cost, &sieges[s]);
        if (scores_out) scores_out[s] = sc;
        total += sc;
    }
    return (double)total / (double)n_sieges;
}
