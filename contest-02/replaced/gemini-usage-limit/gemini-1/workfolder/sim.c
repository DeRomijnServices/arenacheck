#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define GX 24
#define GY 24
#define GZ 10
#define NCELLS (GX * GY * GZ)

// Block types: 0 = empty, 1 = wood, 2 = stone, 3 = iron
static const int BLOCK_COST[4] = {0, 1, 3, 14};
static const int BLOCK_HP[4]   = {0, 30, 80, 240};

typedef struct {
    int x, y, z, type;
} BlockSpec;

// Fast xoshiro256** PRNG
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

static inline double rng_uniform(RNG *r) {
    return (rng_next(r) >> 11) * 0x1.0p-53;
}

static inline double rng_range(RNG *r, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform(r);
}

static inline void rng_normal2(RNG *r, double *n1, double *n2) {
    double u1 = rng_uniform(r);
    if (u1 < 1e-300) u1 = 1e-300;
    double u2 = rng_uniform(r);
    double rad = sqrt(-2.0 * log(u1));
    double th = 6.28318530717958647692 * u2;
    *n1 = rad * cos(th);
    *n2 = rad * sin(th);
}

static inline int idx3(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

static inline int is_core(int x, int y, int z) {
    return (z <= 1) && (x == 11 || x == 12) && (y == 11 || y == 12);
}

// Check and remove all unsupported blocks.
// Returns number of blocks removed.
int check_support(int16_t *hp, uint8_t *btype) {
    uint8_t steps[GX * GY];
    uint8_t prev_steps[GX * GY];
    int removed = 0;

    // z = 0: all standing blocks have 0 sideways steps
    for (int y = 0; y < GY; y++) {
        for (int x = 0; x < GX; x++) {
            int id = idx3(x, y, 0);
            prev_steps[y * GX + x] = (hp[id] > 0) ? 0 : 99;
        }
    }

    for (int z = 1; z < GZ; z++) {
        int any_standing = 0;
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int id = idx3(x, y, z);
                int p2 = y * GX + x;
                if (hp[id] <= 0) {
                    steps[p2] = 99;
                } else {
                    any_standing = 1;
                    if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) {
                        steps[p2] = 0;
                    } else {
                        steps[p2] = prev_steps[p2]; // straight up for free
                    }
                }
            }
        }
        if (!any_standing) {
            memset(prev_steps, 99, sizeof(prev_steps));
            continue;
        }
        // Two relaxation passes: 0 -> 1, then 1 -> 2
        // Pass 1: propagate 0 -> 1
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int p2 = y * GX + x;
                if (steps[p2] == 0) {
                    if (x > 0 && hp[idx3(x-1, y, z)] > 0 && steps[p2 - 1] > 1) steps[p2 - 1] = 1;
                    if (x < GX-1 && hp[idx3(x+1, y, z)] > 0 && steps[p2 + 1] > 1) steps[p2 + 1] = 1;
                    if (y > 0 && hp[idx3(x, y-1, z)] > 0 && steps[p2 - GX] > 1) steps[p2 - GX] = 1;
                    if (y < GY-1 && hp[idx3(x, y+1, z)] > 0 && steps[p2 + GX] > 1) steps[p2 + GX] = 1;
                }
            }
        }
        // Pass 2: propagate 1 -> 2
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int p2 = y * GX + x;
                if (steps[p2] == 1) {
                    if (x > 0 && hp[idx3(x-1, y, z)] > 0 && steps[p2 - 1] > 2) steps[p2 - 1] = 2;
                    if (x < GX-1 && hp[idx3(x+1, y, z)] > 0 && steps[p2 + 1] > 2) steps[p2 + 1] = 2;
                    if (y > 0 && hp[idx3(x, y-1, z)] > 0 && steps[p2 - GX] > 2) steps[p2 - GX] = 2;
                    if (y < GY-1 && hp[idx3(x, y+1, z)] > 0 && steps[p2 + GX] > 2) steps[p2 + GX] = 2;
                }
            }
        }
        // Remove any block with steps > 2
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int p2 = y * GX + x;
                int id = idx3(x, y, z);
                if (hp[id] > 0 && steps[p2] > 2) {
                    hp[id] = 0;
                    btype[id] = 0;
                    steps[p2] = 99;
                    removed++;
                }
            }
        }
        memcpy(prev_steps, steps, sizeof(steps));
    }
    return removed;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static void random_edge_point(RNG *r, double *x0, double *y0) {
    int edge = (int)(rng_next(r) & 3ULL);
    double u = rng_range(r, 0.5, 23.5);
    switch (edge) {
        case 0: *x0 = 0.0;  *y0 = u;    break;
        case 1: *x0 = 24.0; *y0 = u;    break;
        case 2: *x0 = u;    *y0 = 0.0;  break;
        default:*x0 = u;    *y0 = 24.0; break;
    }
}

// Trace parabolic arc and collect ordered cells in [0..23]x[0..23]x[0..9]
static int trace_parabola(double x0, double y0, double xT, double yT, double h_mid, int *out_cells) {
    double dx = xT - x0;
    double dy = yT - y0;
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;

    double disc0 = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc0)) / (2.0 * a);

    double ts[96];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(dx) > 1e-12) {
        double inv_dx = 1.0 / dx;
        for (int k = 0; k <= GX; k++) {
            double t = (k - x0) * inv_dx;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        double inv_dy = 1.0 / dy;
        for (int k = 0; k <= GY; k++) {
            double t = (k - y0) * inv_dy;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    double inv_2a = 0.5 / a;
    for (int k = 0; k <= GZ; k++) {
        double ck = c - (double)k;
        double d = b * b - 4.0 * a * ck;
        if (d > 0.0) {
            double sd = sqrt(d);
            double t1 = (-b + sd) * inv_2a; // smaller root since a < 0
            double t2 = (-b - sd) * inv_2a; // larger root since a < 0
            if (t1 > 0.0 && t1 < t_end) ts[nt++] = t1;
            if (t2 > 0.0 && t2 < t_end) ts[nt++] = t2;
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int prev_cell = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i+1] - ts[i] < 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i+1]);
        int ix = (int)floor(x0 + dx * tm);
        int iy = (int)floor(y0 + dy * tm);
        int iz = (int)floor((a * tm + b) * tm + c);
        if (ix >= 0 && ix < GX && iy >= 0 && iy < GY && iz >= 0 && iz < GZ) {
            int cid = idx3(ix, iy, iz);
            if (cid != prev_cell) {
                out_cells[ncells++] = cid;
                prev_cell = cid;
            }
        }
    }
    return ncells;
}

// Trace ram line at z=0 from (x0, y0) to (xT, yT)
static int trace_ram(double x0, double y0, double xT, double yT, int *out_cells) {
    double dx = xT - x0;
    double dy = yT - y0;
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    if (fabs(dx) > 1e-12) {
        double inv_dx = 1.0 / dx;
        for (int k = 0; k <= GX; k++) {
            double t = (k - x0) * inv_dx;
            if (t > 0.0 && t < 1.0) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        double inv_dy = 1.0 / dy;
        for (int k = 0; k <= GY; k++) {
            double t = (k - y0) * inv_dy;
            if (t > 0.0 && t < 1.0) ts[nt++] = t;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int prev_cell = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i+1] - ts[i] < 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i+1]);
        int ix = (int)floor(x0 + dx * tm);
        int iy = (int)floor(y0 + dy * tm);
        if (ix >= 0 && ix < GX && iy >= 0 && iy < GY) {
            int cid = idx3(ix, iy, 0);
            if (cid != prev_cell) {
                out_cells[ncells++] = cid;
                prev_cell = cid;
            }
        }
    }
    return ncells;
}

static void burn_fire(int start_cid, int16_t *hp, uint8_t *btype) {
    // Neighbours in exact order: up, +x, -x, +y, -y, down
    static const int DX[6] = {0,  1, -1, 0,  0, 0};
    static const int DY[6] = {0,  0,  0, 1, -1, 0};
    static const int DZ[6] = {1,  0,  0, 0,  0, -1};

    int queue[8];
    int head = 0, tail = 0;
    queue[tail++] = start_cid;
    // Mark queued by setting btype = 9 temporarily
    btype[start_cid] = 9;

    while (head < tail && tail < 8) {
        int cur = queue[head++];
        int cz = cur / (GX * GY);
        int rem = cur % (GX * GY);
        int cy = rem / GX;
        int cx = rem % GX;

        for (int d = 0; d < 6; d++) {
            int nx = cx + DX[d];
            int ny = cy + DY[d];
            int nz = cz + DZ[d];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                int nid = idx3(nx, ny, nz);
                if (hp[nid] > 0 && btype[nid] == 1) {
                    btype[nid] = 9;
                    queue[tail++] = nid;
                    if (tail == 8) break;
                }
            }
        }
    }

    for (int i = 0; i < tail; i++) {
        hp[queue[i]] = 0;
        btype[queue[i]] = 0;
    }
    check_support(hp, btype);
}

// Validate a fort design. Returns 0 if valid, otherwise positive error code.
int validate_fort(int nblocks, const int *xs, const int *ys, const int *zs, const int *types, int *out_cost) {
    int16_t hp[NCELLS];
    uint8_t btype[NCELLS];
    memset(hp, 0, sizeof(hp));
    memset(btype, 0, sizeof(btype));

    int cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int x = xs[i], y = ys[i], z = zs[i], t = types[i];
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return 1; // outside grid
        if (t < 1 || t > 3) return 2; // unknown type
        if (is_core(x, y, z)) return 3; // inside core
        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) return 4; // ground exclusion
        int id = idx3(x, y, z);
        if (hp[id] > 0) return 5; // duplicate cell
        hp[id] = BLOCK_HP[t];
        btype[id] = (uint8_t)t;
        cost += BLOCK_COST[t];
    }
    if (out_cost) *out_cost = cost;
    if (cost > 1000) return 6; // over budget
    int removed = check_support(hp, btype);
    if (removed > 0) return 7; // unsupported block
    return 0;
}

// Simulate num_sieges sieges with deterministic seeds starting at base_seed.
// Optionally records cause of death: 1 = boulder, 2 = ram.
double simulate_fort(
    int nblocks, const int *xs, const int *ys, const int *zs, const int *types,
    int num_sieges, uint64_t base_seed,
    int *out_scores, int *out_death_by_ram
) {
    int16_t init_hp[NCELLS];
    uint8_t init_btype[NCELLS];
    memset(init_hp, 0, sizeof(init_hp));
    memset(init_btype, 0, sizeof(init_btype));

    int init_cost = 0;
    int *cell_ids = (int *)malloc(sizeof(int) * (nblocks > 0 ? nblocks : 1));
    for (int i = 0; i < nblocks; i++) {
        int id = idx3(xs[i], ys[i], zs[i]);
        cell_ids[i] = id;
        init_hp[id] = BLOCK_HP[types[i]];
        init_btype[id] = (uint8_t)types[i];
        init_cost += BLOCK_COST[types[i]];
    }

    int16_t hp[NCELLS];
    uint8_t btype[NCELLS];
    int path[128];
    uint8_t shot_kinds[128]; // 0 = boulder, 1 = firepot

    long total_waves = 0;
    int ram_deaths = 0;

    for (int s = 0; s < num_sieges; s++) {
        RNG rng;
        rng_seed(&rng, base_seed + (uint64_t)s * 1000003ULL);

        memcpy(hp, init_hp, sizeof(hp));
        memcpy(btype, init_btype, sizeof(btype));
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        int died_to = 0;

        for (int wave = 1; wave <= 40; wave++) {
            int nboulders = 4 + wave;
            int nfires = (wave % 2 == 0) ? wave : 0;
            int nshots = nboulders + nfires;

            for (int i = 0; i < nboulders; i++) shot_kinds[i] = 0;
            for (int i = 0; i < nfires; i++) shot_kinds[nboulders + i] = 1;

            // Fisher-Yates shuffle
            for (int i = nshots - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                uint8_t tmp = shot_kinds[i];
                shot_kinds[i] = shot_kinds[j];
                shot_kinds[j] = tmp;
            }

            for (int k = 0; k < nshots; k++) {
                double x0, y0, n1, n2;
                random_edge_point(&rng, &x0, &y0);
                rng_normal2(&rng, &n1, &n2);
                double h_mid = rng_range(&rng, 3.0, 9.0);

                if (shot_kinds[k] == 0) {
                    // Boulder
                    double xT = 12.0 + 1.6 * n1;
                    double yT = 12.0 + 1.6 * n2;
                    int ncells = trace_parabola(x0, y0, xT, yT, h_mid, path);
                    int dmg = 60 + 6 * wave;
                    for (int c = 0; c < ncells; c++) {
                        int cid = path[c];
                        int cz = cid / (GX * GY);
                        int rem = cid % (GX * GY);
                        int cy = rem / GX;
                        int cx = rem % GX;
                        if (is_core(cx, cy, cz)) {
                            core_hp -= dmg;
                            break;
                        }
                        if (hp[cid] > 0) {
                            if (hp[cid] > dmg) {
                                hp[cid] -= (int16_t)dmg;
                                break;
                            } else {
                                dmg -= hp[cid];
                                hp[cid] = 0;
                                btype[cid] = 0;
                                check_support(hp, btype);
                                if (dmg <= 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) {
                        died_to = 1;
                        break;
                    }
                } else {
                    // Fire pot
                    double xT = 12.0 + 2.4 * n1;
                    double yT = 12.0 + 2.4 * n2;
                    int ncells = trace_parabola(x0, y0, xT, yT, h_mid, path);
                    for (int c = 0; c < ncells; c++) {
                        int cid = path[c];
                        int cz = cid / (GX * GY);
                        int rem = cid % (GX * GY);
                        int cy = rem / GX;
                        int cx = rem % GX;
                        if (is_core(cx, cy, cz)) {
                            break;
                        }
                        if (hp[cid] > 0) {
                            if (btype[cid] == 1) {
                                burn_fire(cid, hp, btype);
                            }
                            break;
                        }
                    }
                }
            }

            if (core_hp <= 0) break;

            // Rams
            if (wave % 3 == 0) {
                for (int r = 0; r < 2; r++) {
                    double x0, y0;
                    random_edge_point(&rng, &x0, &y0);
                    double xT = rng_range(&rng, 11.1, 12.9);
                    double yT = rng_range(&rng, 11.1, 12.9);
                    int ncells = trace_ram(x0, y0, xT, yT, path);
                    int dmg = 200 + 20 * wave;
                    for (int c = 0; c < ncells; c++) {
                        int cid = path[c];
                        int cy = (cid % (GX * GY)) / GX;
                        int cx = cid % GX;
                        if (is_core(cx, cy, 0)) {
                            core_hp -= dmg;
                            break;
                        }
                        if (hp[cid] > 0) {
                            if (hp[cid] > dmg) {
                                hp[cid] -= (int16_t)dmg;
                                break;
                            } else {
                                dmg -= hp[cid];
                                hp[cid] = 0;
                                btype[cid] = 0;
                                check_support(hp, btype);
                                if (dmg <= 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) {
                        died_to = 2;
                        break;
                    }
                }
            }

            if (core_hp <= 0) break;

            survived = wave;
            if (wave == 40) break;

            // Repair phase: walk once through list in order
            if (coins > 0) {
                for (int i = 0; i < nblocks; i++) {
                    int cid = cell_ids[i];
                    if (hp[cid] > 0) continue; // still standing (even if damaged)
                    int t = types[i];
                    int c = BLOCK_COST[t];
                    if (coins < c) continue;
                    int z = zs[i];
                    int can_place = 0;
                    if (z == 0) {
                        can_place = 1; // ground
                    } else if (z == 2 && (xs[i] == 11 || xs[i] == 12) && (ys[i] == 11 || ys[i] == 12)) {
                        can_place = 1; // core directly below
                    } else {
                        int below_id = cid - (GX * GY);
                        if (hp[below_id] > 0) can_place = 1; // standing block directly below
                    }
                    if (can_place) {
                        coins -= c;
                        hp[cid] = BLOCK_HP[t];
                        btype[cid] = (uint8_t)t;
                    }
                }
            }
        }

        if (out_scores) out_scores[s] = survived;
        if (died_to == 2) ram_deaths++;
        total_waves += survived;
    }

    free(cell_ids);
    if (out_death_by_ram) *out_death_by_ram = ram_deaths;
    return (double)total_waves / (double)num_sieges;
}
