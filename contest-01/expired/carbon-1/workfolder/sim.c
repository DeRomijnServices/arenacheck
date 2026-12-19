#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

#define GX 24
#define GY 24
#define GZ 10

// Block types: 0 = empty, 1 = wood, 2 = stone, 3 = iron, 4 = core
static const int COST[4] = {0, 1, 3, 14};
static const int MAXHP[4] = {0, 30, 80, 240};

typedef struct {
    int x, y, z, type;
} BlockSpec;

// xoshiro256** PRNG
typedef struct {
    uint64_t s[4];
} RNG;

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static uint64_t splitmix64(uint64_t *x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void rng_seed(RNG *rng, uint64_t seed) {
    for (int i = 0; i < 4; i++) rng->s[i] = splitmix64(&seed);
}

static inline uint64_t rng_next(RNG *rng) {
    const uint64_t result = rotl(rng->s[1] * 5, 7) * 9;
    const uint64_t t = rng->s[1] << 17;
    rng->s[2] ^= rng->s[0];
    rng->s[3] ^= rng->s[1];
    rng->s[1] ^= rng->s[2];
    rng->s[0] ^= rng->s[3];
    rng->s[2] ^= t;
    rng->s[3] = rotl(rng->s[3], 45);
    return result;
}

static inline double rng_uniform01(RNG *rng) {
    return (rng_next(rng) >> 11) * 0x1.0p-53;
}

static inline double rng_uniform(RNG *rng, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform01(rng);
}

static void rng_normal2(RNG *rng, double sigma, double *n1, double *n2) {
    double u1 = rng_uniform01(rng);
    if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_uniform01(rng);
    double r = sigma * sqrt(-2.0 * log(u1));
    double theta = 2.0 * M_PI * u2;
    *n1 = r * cos(theta);
    *n2 = r * sin(theta);
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline int idx3(int x, int y, int z) {
    return (z * GY + y) * GX + x;
}

// Enforce support across grid; removes unsupported blocks. Returns number removed.
static int enforce_support(uint8_t *btype, int16_t *bhp) {
    uint8_t dist[GX * GY * GZ];
    memset(dist, 99, sizeof(dist));
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    for (int z = 0; z < GZ; z++) {
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int id = idx3(x, y, z);
                if (btype[id] == 0 || btype[id] == 4) continue;
                if (z == 0) {
                    dist[id] = 0;
                } else if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) {
                    dist[id] = 0;
                } else {
                    int below = idx3(x, y, z - 1);
                    if (btype[below] >= 1 && btype[below] <= 3) {
                        dist[id] = dist[below];
                    }
                }
            }
        }
        // Pass 1: dist 0 -> 1
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int id = idx3(x, y, z);
                if (btype[id] < 1 || btype[id] > 3 || dist[id] <= 1) continue;
                for (int d = 0; d < 4; d++) {
                    int nx = x + dx[d], ny = y + dy[d];
                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                        int nid = idx3(nx, ny, z);
                        if (btype[nid] >= 1 && btype[nid] <= 3 && dist[nid] == 0) {
                            dist[id] = 1;
                            break;
                        }
                    }
                }
            }
        }
        // Pass 2: dist 1 -> 2
        for (int y = 0; y < GY; y++) {
            for (int x = 0; x < GX; x++) {
                int id = idx3(x, y, z);
                if (btype[id] < 1 || btype[id] > 3 || dist[id] <= 2) continue;
                for (int d = 0; d < 4; d++) {
                    int nx = x + dx[d], ny = y + dy[d];
                    if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                        int nid = idx3(nx, ny, z);
                        if (btype[nid] >= 1 && btype[nid] <= 3 && dist[nid] == 1) {
                            dist[id] = 2;
                            break;
                        }
                    }
                }
            }
        }
    }

    int removed = 0;
    for (int i = 0; i < GX * GY * GZ; i++) {
        if (btype[i] >= 1 && btype[i] <= 3 && dist[i] > 2) {
            btype[i] = 0;
            bhp[i] = 0;
            removed++;
        }
    }
    return removed;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

// Compute ordered list of cell indices traversed by curve x(t)=x0+vx*t, y(t)=y0+vy*t, z(t)=a*t^2+b*t+c for t in [0, t_end]
static int trace_curve(double x0, double y0, double z0, double vx, double vy, double a, double b, double t_end, int *cells_out, int max_cells) {
    double ts[160];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(vx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = ((double)k - x0) / vx;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = ((double)k - y0) / vy;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    if (fabs(a) > 1e-12) {
        for (int k = 0; k <= GZ; k++) {
            double c = z0 - (double)k;
            double disc = b * b - 4.0 * a * c;
            if (disc > 0.0) {
                double sd = sqrt(disc);
                double t1 = (-b - sd) / (2.0 * a);
                double t2 = (-b + sd) / (2.0 * a);
                if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
                if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
            }
        }
    }

    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    int prev_id = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double px = x0 + vx * tm;
        double py = y0 + vy * tm;
        double pz = (a * tm + b) * tm + z0;
        int ix = (int)floor(px);
        int iy = (int)floor(py);
        int iz = (int)floor(pz);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY || iz < 0 || iz >= GZ) {
            // Once outside xy grid (after t>0), can't re-enter since x(t), y(t) are linear;
            // Note: z could theoretically go >=10 and come back if h_mid>9, though h_mid<=9 keeps z<=9.003.
            if (ix < 0 || ix >= GX || iy < 0 || iy >= GY || iz < 0) break;
            continue;
        }
        int id = idx3(ix, iy, iz);
        if (id != prev_id && ncells < max_cells) {
            cells_out[ncells++] = id;
            prev_id = id;
        }
    }
    return ncells;
}

static void random_edge_point(RNG *rng, double *x0, double *y0) {
    int edge = (int)(rng_next(rng) & 3ULL);
    double u = rng_uniform(rng, 0.5, 23.5);
    if (edge == 0) { *x0 = 0.0; *y0 = u; }
    else if (edge == 1) { *x0 = 24.0; *y0 = u; }
    else if (edge == 2) { *x0 = u; *y0 = 0.0; }
    else { *x0 = u; *y0 = 24.0; }
}

static void fire_spread(int start_id, uint8_t *btype, int16_t *bhp) {
    // Order: up, +x, -x, +y, -y, down
    const int dx[6] = {0, 1, -1, 0, 0, 0};
    const int dy[6] = {0, 0, 0, 1, -1, 0};
    const int dz[6] = {1, 0, 0, 0, 0, -1};

    int burned[8];
    int nburned = 0;
    burned[nburned++] = start_id;
    int head = 0;

    while (head < nburned && nburned < 8) {
        int cur = burned[head++];
        int cz = cur / (GX * GY);
        int rem = cur % (GX * GY);
        int cy = rem / GX;
        int cx = rem % GX;

        for (int d = 0; d < 6 && nburned < 8; d++) {
            int nx = cx + dx[d], ny = cy + dy[d], nz = cz + dz[d];
            if (nx < 0 || nx >= GX || ny < 0 || ny >= GY || nz < 0 || nz >= GZ) continue;
            int nid = idx3(nx, ny, nz);
            if (btype[nid] != 1) continue; // must be wood
            int seen = 0;
            for (int k = 0; k < nburned; k++) {
                if (burned[k] == nid) { seen = 1; break; }
            }
            if (!seen) {
                burned[nburned++] = nid;
            }
        }
    }

    for (int k = 0; k < nburned; k++) {
        btype[burned[k]] = 0;
        bhp[burned[k]] = 0;
    }
    enforce_support(btype, bhp);
}

// Validate fort; returns 0 if valid, >0 error code otherwise
int validate_fort(const BlockSpec *blocks, int nblocks, int *initial_cost_out) {
    uint8_t btype[GX * GY * GZ];
    int16_t bhp[GX * GY * GZ];
    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));
    for (int x = 11; x <= 12; x++)
        for (int y = 11; y <= 12; y++)
            for (int z = 0; z <= 1; z++)
                btype[idx3(x, y, z)] = 4;

    int cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return 1; // outside
        if (t < 1 || t > 3) return 2; // unknown type
        if (is_core(x, y, z)) return 3; // inside core
        int id = idx3(x, y, z);
        if (btype[id] != 0) return 4; // duplicate
        btype[id] = (uint8_t)t;
        bhp[id] = (int16_t)MAXHP[t];
        cost += COST[t];
    }
    if (cost > 1000) return 5; // over budget
    int removed = enforce_support(btype, bhp);
    if (removed > 0) return 6; // unsupported block
    if (initial_cost_out) *initial_cost_out = cost;
    return 0;
}

int simulate_one(const BlockSpec *blocks, int nblocks, uint64_t seed) {
    uint8_t btype[GX * GY * GZ];
    int16_t bhp[GX * GY * GZ];
    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));

    for (int x = 11; x <= 12; x++)
        for (int y = 11; y <= 12; y++)
            for (int z = 0; z <= 1; z++)
                btype[idx3(x, y, z)] = 4;

    int coins = 1000;
    for (int i = 0; i < nblocks; i++) {
        int id = idx3(blocks[i].x, blocks[i].y, blocks[i].z);
        int t = blocks[i].type;
        btype[id] = (uint8_t)t;
        bhp[id] = (int16_t)MAXHP[t];
        coins -= COST[t];
    }

    int core_hp = 100;
    RNG rng;
    rng_seed(&rng, seed);

    int cells[160];
    uint8_t shots[100]; // 0 = boulder, 1 = firepot

    for (int wave = 1; wave <= 40; wave++) {
        int nboulders = 4 + wave;
        int nfire = (wave % 2 == 0) ? wave : 0;
        int nshots = nboulders + nfire;
        for (int i = 0; i < nboulders; i++) shots[i] = 0;
        for (int i = 0; i < nfire; i++) shots[nboulders + i] = 1;

        // Fisher-Yates shuffle
        for (int i = nshots - 1; i > 0; i--) {
            int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
            uint8_t tmp = shots[i]; shots[i] = shots[j]; shots[j] = tmp;
        }

        for (int s = 0; s < nshots; s++) {
            double x0, y0;
            random_edge_point(&rng, &x0, &y0);
            double sigma = (shots[s] == 0) ? 1.6 : 2.4;
            double dx, dy;
            rng_normal2(&rng, sigma, &dx, &dy);
            double x1 = 12.0 + dx;
            double y1 = 12.0 + dy;
            double h_mid = rng_uniform(&rng, 3.0, 9.0);
            double a = 3.0 - 4.0 * h_mid;
            double b = 4.0 * h_mid - 2.5;
            // Ground root t_end > 1 of a*t^2 + b*t + 0.5 = 0
            double disc = b * b - 4.0 * a * 0.5;
            double t_end = (-b - sqrt(disc)) / (2.0 * a); // since a < 0, (-b - sqrt)/(2a) is the positive root

            int nc = trace_curve(x0, y0, 0.5, x1 - x0, y1 - y0, a, b, t_end, cells, 160);

            if (shots[s] == 0) {
                // Boulder
                int dmg = 60 + 6 * wave;
                for (int c = 0; c < nc && dmg > 0; c++) {
                    int id = cells[c];
                    uint8_t t = btype[id];
                    if (t == 0) continue;
                    if (t == 4) {
                        core_hp -= dmg;
                        dmg = 0;
                        break;
                    }
                    if (dmg < bhp[id]) {
                        bhp[id] -= (int16_t)dmg;
                        dmg = 0;
                        break;
                    } else {
                        dmg -= bhp[id];
                        btype[id] = 0;
                        bhp[id] = 0;
                        enforce_support(btype, bhp);
                    }
                }
            } else {
                // Fire pot
                for (int c = 0; c < nc; c++) {
                    int id = cells[c];
                    uint8_t t = btype[id];
                    if (t == 0) continue;
                    if (t == 1) {
                        fire_spread(id, btype, bhp);
                    }
                    // Stops at first block or core regardless
                    break;
                }
            }

            if (core_hp <= 0) return wave - 1;
        }

        // Rams every 3rd wave
        if (wave % 3 == 0) {
            for (int r = 0; r < 2; r++) {
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double x1 = rng_uniform(&rng, 11.1, 12.9);
                double y1 = rng_uniform(&rng, 11.1, 12.9);
                int nc = trace_curve(x0, y0, 0.5, x1 - x0, y1 - y0, 0.0, 0.0, 1.0, cells, 160);
                int dmg = 200 + 20 * wave;
                for (int c = 0; c < nc && dmg > 0; c++) {
                    int id = cells[c];
                    uint8_t t = btype[id];
                    if (t == 0) continue;
                    if (t == 4) {
                        core_hp -= dmg;
                        dmg = 0;
                        break;
                    }
                    if (dmg < bhp[id]) {
                        bhp[id] -= (int16_t)dmg;
                        dmg = 0;
                        break;
                    } else {
                        dmg -= bhp[id];
                        btype[id] = 0;
                        bhp[id] = 0;
                        enforce_support(btype, bhp);
                    }
                }
                if (core_hp <= 0) return wave - 1;
            }
        }

        if (wave == 40) return 40;

        // End of wave repairs
        for (int i = 0; i < nblocks; i++) {
            int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
            int id = idx3(x, y, z);
            if (btype[id] != 0) continue; // still standing (or core)
            int c = COST[t];
            if (coins < c) continue;
            int supported_below = 0;
            if (z == 0) {
                supported_below = 1;
            } else if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) {
                supported_below = 1;
            } else {
                uint8_t bt_below = btype[idx3(x, y, z - 1)];
                if (bt_below >= 1 && bt_below <= 3) supported_below = 1;
            }
            if (supported_below) {
                btype[id] = (uint8_t)t;
                bhp[id] = (int16_t)MAXHP[t];
                coins -= c;
            }
        }
    }
    return 40;
}

double simulate_many(const BlockSpec *blocks, int nblocks, int nruns, uint64_t base_seed, int *scores_out) {
    long total = 0;
    for (int r = 0; r < nruns; r++) {
        int sc = simulate_one(blocks, nblocks, base_seed + (uint64_t)r * 1000003ULL);
        if (scores_out) scores_out[r] = sc;
        total += sc;
    }
    return (double)total / (double)nruns;
}
