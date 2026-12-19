#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define NX 24
#define NY 24
#define NZ 10
#define NCELLS (NX * NY * NZ)
#define MAX_WAVES 40

// Cell index: z * 576 + y * 24 + x
static inline int cell_idx(int x, int y, int z) {
    return (z * NY + y) * NX + x;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

// Block types: 0 = empty, 1 = wood, 2 = stone, 3 = iron, 4 = core
static const int BLOCK_COST[4] = {0, 1, 3, 14};
static const int BLOCK_HP[4]   = {0, 30, 80, 240};

typedef struct {
    uint8_t x, y, z, type;
} BlockSpec;

// Shot types: 0 = boulder, 1 = firepot, 2 = ram
typedef struct {
    uint8_t type;
    uint8_t len;
    uint16_t dmg;
    uint32_t offset; // into cells pool
} Shot;

typedef struct {
    uint32_t shot_start[MAX_WAVES + 1]; // per wave range in shots array
} SiegeMeta;

typedef struct {
    int num_sieges;
    SiegeMeta *sieges;
    Shot *shots;
    uint32_t num_shots;
    uint16_t *cell_pool;
    uint32_t pool_size;
} SimBank;

// Fast high-quality PRNG (xoshiro256**)
static uint64_t rng_s[4];
static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}
static uint64_t rng_next(void) {
    const uint64_t result = rotl(rng_s[1] * 5, 7) * 9;
    const uint64_t t = rng_s[1] << 17;
    rng_s[2] ^= rng_s[0];
    rng_s[3] ^= rng_s[1];
    rng_s[1] ^= rng_s[2];
    rng_s[0] ^= rng_s[3];
    rng_s[2] ^= t;
    rng_s[3] = rotl(rng_s[3], 45);
    return result;
}
static void rng_seed(uint64_t seed) {
    for (int i = 0; i < 4; i++) {
        seed += 0x9e3779b97f4a7c15ULL;
        uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        rng_s[i] = z ^ (z >> 31);
    }
}
static inline double rand_uniform(double lo, double hi) {
    double u = (rng_next() >> 11) * 0x1.0p-53;
    return lo + u * (hi - lo);
}
static double rand_normal(double sigma) {
    double u1, u2;
    do { u1 = (rng_next() >> 11) * 0x1.0p-53; } while (u1 <= 1e-15);
    u2 = (rng_next() >> 11) * 0x1.0p-53;
    return sigma * sqrt(-2.0 * log(u1)) * cos(2.0 * M_PI * u2);
}

static void random_edge_point(double *x0, double *y0) {
    int edge = (int)(rng_next() & 3ULL);
    double p = rand_uniform(0.5, 23.5);
    if (edge == 0)      { *x0 = 0.0;  *y0 = p; }
    else if (edge == 1) { *x0 = 24.0; *y0 = p; }
    else if (edge == 2) { *x0 = p;    *y0 = 0.0; }
    else                { *x0 = p;    *y0 = 24.0; }
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

// Trace parabola from (x0, y0, 0.5) to target (xt, yt, 1.0) with halfway height hm
// If is_ram == 1, trace straight line at z = 0.5 to (xt, yt) (and beyond until grid exit)
static int trace_path(double x0, double y0, double xt, double yt, double hm, int is_ram, uint16_t *out_cells) {
    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;

    double dx = xt - x0;
    double dy = yt - y0;
    double a = 0.0, b = 0.0, c = 0.5;
    double s_end = 100.0;

    if (!is_ram) {
        a = 3.0 - 4.0 * hm;
        b = 4.0 * hm - 2.5;
        // Ground hit: a*s^2 + b*s + 0.5 = 0, a < 0, root with s > 0
        double disc = b * b - 4.0 * a * c;
        if (disc >= 0.0) {
            double s_ground = (-b - sqrt(disc)) / (2.0 * a); // since a < 0, -sqrt gives larger positive root
            if (s_ground > 0.0 && s_ground < s_end) s_end = s_ground;
        }
    }

    // X plane crossings k = 0..24
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double s = (k - x0) / dx;
            if (s > 1e-11 && s < s_end) ts[nt++] = s;
        }
    }
    // Y plane crossings k = 0..24
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double s = (k - y0) / dy;
            if (s > 1e-11 && s < s_end) ts[nt++] = s;
        }
    }
    // Z plane crossings k = 1..10
    if (!is_ram) {
        for (int k = 1; k <= 10; k++) {
            double ck = c - (double)k;
            double disc = b * b - 4.0 * a * ck;
            if (disc > 0.0) {
                double sq = sqrt(disc);
                double s1 = (-b + sq) / (2.0 * a);
                double s2 = (-b - sq) / (2.0 * a);
                if (s1 > 1e-11 && s1 < s_end) ts[nt++] = s1;
                if (s2 > 1e-11 && s2 < s_end) ts[nt++] = s2;
            }
        }
    }
    ts[nt++] = s_end;

    qsort(ts, nt, sizeof(double), cmp_double);

    int count = 0;
    int prev_cell = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double sm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + sm * dx;
        double ym = y0 + sm * dy;
        double zm = is_ram ? 0.5 : (a * sm * sm + b * sm + c);

        if (xm < 0.0 || xm >= 24.0 || ym < 0.0 || ym >= 24.0) {
            if (sm > 1e-9) break; // exited convex grid
            continue;
        }
        if (zm < 0.0) break;
        if (zm >= 10.0) continue;

        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        int iz = (int)floor(zm);
        if (ix < 0 || ix >= 24 || iy < 0 || iy >= 24 || iz < 0 || iz >= 10) continue;

        int cid = cell_idx(ix, iy, iz);
        if (cid != prev_cell) {
            if (count < 250) {
                out_cells[count++] = (uint16_t)cid;
                prev_cell = cid;
            }
            if (is_core(ix, iy, iz)) {
                // Once a boulder or ram reaches the core it stops;
                // Wait: what if a fire pot passes through core? Let's keep tracing for fire pot just in case,
                // or check in simulation! Actually let's NOT break on core here so simulation decides!
            }
        }
    }
    return count;
}

SimBank* create_bank(int num_sieges, uint64_t seed) {
    rng_seed(seed);
    SimBank *bank = (SimBank *)calloc(1, sizeof(SimBank));
    bank->num_sieges = num_sieges;
    bank->sieges = (SiegeMeta *)calloc(num_sieges, sizeof(SiegeMeta));

    // Max shots per siege = 1426
    uint32_t max_shots = (uint32_t)num_sieges * 1426;
    bank->shots = (Shot *)malloc(max_shots * sizeof(Shot));

    uint32_t pool_cap = max_shots * 32;
    bank->cell_pool = (uint16_t *)malloc(pool_cap * sizeof(uint16_t));
    uint32_t shot_idx = 0;
    uint32_t pool_idx = 0;

    uint16_t tmp_cells[256];
    uint8_t mix_types[128];

    for (int s = 0; s < num_sieges; s++) {
        for (int n = 1; n <= MAX_WAVES; n++) {
            bank->sieges[s].shot_start[n - 1] = shot_idx;
            int nb = 4 + n;
            int nf = (n % 2 == 0) ? n : 0;
            int nmix = nb + nf;
            for (int i = 0; i < nb; i++) mix_types[i] = 0;
            for (int i = 0; i < nf; i++) mix_types[nb + i] = 1;
            // Fisher-Yates shuffle
            for (int i = nmix - 1; i > 0; i--) {
                int j = (int)(rng_next() % (uint64_t)(i + 1));
                uint8_t t = mix_types[i];
                mix_types[i] = mix_types[j];
                mix_types[j] = t;
            }

            for (int i = 0; i < nmix; i++) {
                uint8_t stype = mix_types[i];
                double x0, y0;
                random_edge_point(&x0, &y0);
                double sigma = (stype == 0) ? 1.6 : 2.4;
                double xt = 12.0 + rand_normal(sigma);
                double yt = 12.0 + rand_normal(sigma);
                double hm = rand_uniform(3.0, 9.0);
                int len = trace_path(x0, y0, xt, yt, hm, 0, tmp_cells);

                if (pool_idx + len > pool_cap) {
                    pool_cap *= 2;
                    bank->cell_pool = (uint16_t *)realloc(bank->cell_pool, pool_cap * sizeof(uint16_t));
                }
                memcpy(&bank->cell_pool[pool_idx], tmp_cells, len * sizeof(uint16_t));
                bank->shots[shot_idx].type = stype;
                bank->shots[shot_idx].len = (uint8_t)len;
                bank->shots[shot_idx].dmg = (stype == 0) ? (uint16_t)(60 + 6 * n) : 0;
                bank->shots[shot_idx].offset = pool_idx;
                pool_idx += len;
                shot_idx++;
            }

            if (n % 3 == 0) {
                for (int r = 0; r < 2; r++) {
                    double x0, y0;
                    random_edge_point(&x0, &y0);
                    double xt = rand_uniform(11.1, 12.9);
                    double yt = rand_uniform(11.1, 12.9);
                    int len = trace_path(x0, y0, xt, yt, 0.0, 1, tmp_cells);
                    if (pool_idx + len > pool_cap) {
                        pool_cap *= 2;
                        bank->cell_pool = (uint16_t *)realloc(bank->cell_pool, pool_cap * sizeof(uint16_t));
                    }
                    memcpy(&bank->cell_pool[pool_idx], tmp_cells, len * sizeof(uint16_t));
                    bank->shots[shot_idx].type = 2;
                    bank->shots[shot_idx].len = (uint8_t)len;
                    bank->shots[shot_idx].dmg = (uint16_t)(200 + 20 * n);
                    bank->shots[shot_idx].offset = pool_idx;
                    pool_idx += len;
                    shot_idx++;
                }
            }
        }
        bank->sieges[s].shot_start[MAX_WAVES] = shot_idx;
    }
    bank->num_shots = shot_idx;
    bank->pool_size = pool_idx;
    return bank;
}

void free_bank(SimBank *bank) {
    if (!bank) return;
    free(bank->sieges);
    free(bank->shots);
    free(bank->cell_pool);
    free(bank);
}

// Fast bounded enforce_support starting from z_start up to max_z within xy bounds [x0..x1]x[y0..y1]
static void enforce_support_fast(uint8_t *btype, int16_t *bhp, int z_start, int max_z, int x0, int x1, int y0, int y1) {
    if (z_start > max_z) return;
    uint8_t dist[NX * NY];
    uint8_t prev_dist[NX * NY];

    // If starting at z_start > 0, compute prev_dist at z_start - 1?
    // Wait: a standing block at z_start - 1 might have dist 0, 1, or 2! We must know its actual dist (0, 1, or 2),
    // NOT assume 0! So start from z = 0 up to max_z, restricted to [x0..x1]x[y0..y1]!
    // Wait: at z = 0, ALL standing blocks have dist = 0! So if z_start >= 1, at z = 0 prev_dist is trivially 0 wherever btype != 0!
    // Thus starting loop at z = (z_start > 1 ? 1 : z_start) with prev_dist initialized from z=0 if starting at z=1 saves z=0!
    int z0 = (z_start <= 1) ? z_start : 1;
    if (z0 == 1) {
        for (int y = y0; y <= y1; y++) {
            int row = y * NX;
            for (int x = x0; x <= x1; x++) {
                prev_dist[row + x] = (btype[row + x] != 0) ? 0 : 99;
            }
        }
    }

    for (int z = z0; z <= max_z; z++) {
        int z_off = z * NX * NY;
        int has_any = 0;
        for (int y = y0; y <= y1; y++) {
            int row = y * NX;
            for (int x = x0; x <= x1; x++) {
                int i = row + x;
                if (btype[z_off + i] == 0) {
                    dist[i] = 99;
                } else {
                    has_any = 1;
                    if (z == 0) {
                        dist[i] = 0;
                    } else if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) {
                        dist[i] = 0;
                    } else {
                        dist[i] = prev_dist[i];
                    }
                }
            }
        }

        if (!has_any) {
            if (z < 2) {
                for (int y = y0; y <= y1; y++) {
                    int row = y * NX;
                    for (int x = x0; x <= x1; x++) prev_dist[row + x] = 99;
                }
                continue;
            } else {
                // No blocks at z >= 2 means all blocks at z' > z have no support either!
                for (int zz = z + 1; zz <= max_z; zz++) {
                    int zz_off = zz * NX * NY;
                    for (int y = y0; y <= y1; y++) {
                        int row = y * NX;
                        for (int x = x0; x <= x1; x++) {
                            btype[zz_off + row + x] = 0;
                            bhp[zz_off + row + x] = 0;
                        }
                    }
                }
                break;
            }
        }

        if (z > 0) {
            for (int step = 0; step < 2; step++) {
                for (int y = y0; y <= y1; y++) {
                    int row = y * NX;
                    for (int x = x0; x <= x1; x++) {
                        int idx = row + x;
                        if (btype[z_off + idx] == 0 || dist[idx] == 0) continue;
                        uint8_t best = dist[idx];
                        if (x > x0 && dist[idx - 1]  + 1 < best) best = dist[idx - 1]  + 1;
                        if (x < x1 && dist[idx + 1]  + 1 < best) best = dist[idx + 1]  + 1;
                        if (y > y0 && dist[idx - NX] + 1 < best) best = dist[idx - NX] + 1;
                        if (y < y1 && dist[idx + NX] + 1 < best) best = dist[idx + NX] + 1;
                        dist[idx] = best;
                    }
                }
            }
        }

        int removed_any = 0;
        for (int y = y0; y <= y1; y++) {
            int row = y * NX;
            for (int x = x0; x <= x1; x++) {
                int i = row + x;
                if (btype[z_off + i] != 0 && dist[i] > 2) {
                    btype[z_off + i] = 0;
                    bhp[z_off + i] = 0;
                    dist[i] = 99;
                    removed_any = 1;
                }
                prev_dist[i] = dist[i];
            }
        }
        (void)removed_any;
    }
}

static void enforce_support(uint8_t *btype, int16_t *bhp) {
    enforce_support_fast(btype, bhp, 0, NZ - 1, 0, NX - 1, 0, NY - 1);
}

// Validate fort: returns 0 if valid, else positive error code
int validate_fort(const BlockSpec *blocks, int nblocks) {
    uint8_t btype[NCELLS];
    int16_t bhp[NCELLS];
    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));

    int cost = 0;
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= NX || y < 0 || y >= NY || z < 0 || z >= NZ) return 1; // out of grid
        if (is_core(x, y, z)) return 2; // inside core
        if (t < 1 || t > 3) return 3; // unknown type
        int cid = cell_idx(x, y, z);
        if (btype[cid] != 0) return 4; // duplicate
        btype[cid] = (uint8_t)t;
        bhp[cid] = (int16_t)BLOCK_HP[t];
        cost += BLOCK_COST[t];
    }
    if (cost > 1000) return 5; // over budget

    enforce_support(btype, bhp);
    for (int i = 0; i < nblocks; i++) {
        int cid = cell_idx(blocks[i].x, blocks[i].y, blocks[i].z);
        if (btype[cid] == 0) return 6; // unsupported block
    }
    return 0;
}

typedef struct {
    double mean_waves;
    double se_waves;
    double mean_coins_left;
    int ram_deaths;
    int boulder_deaths;
    int survived_all;
    int out_of_coins; // coins < 3 at death
} DiagStats;

// Run simulation on bank; writes per-siege score into out_scores (optional) and returns mean score
double evaluate_fort_diag(const SimBank *bank, const BlockSpec *blocks, int nblocks, int *out_scores, DiagStats *diag) {
    uint8_t init_btype[NCELLS];
    int16_t init_bhp[NCELLS];
    memset(init_btype, 0, sizeof(init_btype));
    memset(init_bhp, 0, sizeof(init_bhp));

    int init_cost = 0;
    int max_z = 0;
    int z1_x0 = NX, z1_x1 = -1, z1_y0 = NY, z1_y1 = -1;
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
        int cid = cell_idx(x, y, z);
        uint8_t t = blocks[i].type;
        init_btype[cid] = t;
        init_bhp[cid] = (int16_t)BLOCK_HP[t];
        init_cost += BLOCK_COST[t];
        if (z > max_z) max_z = z;
        if (z >= 1) {
            if (x < z1_x0) z1_x0 = x;
            if (x > z1_x1) z1_x1 = x;
            if (y < z1_y0) z1_y0 = y;
            if (y > z1_y1) z1_y1 = y;
        }
    }
    // Core top (11..12, 11..12) can also support z>=2 blocks within z1 box
    if (max_z >= 2) {
        if (11 < z1_x0) z1_x0 = 11;
        if (12 > z1_x1) z1_x1 = 12;
        if (11 < z1_y0) z1_y0 = 11;
        if (12 > z1_y1) z1_y1 = 12;
    }

    int *spec_cid = (int *)malloc(nblocks * sizeof(int));
    int *spec_below = (int *)malloc(nblocks * sizeof(int));
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
        spec_cid[i] = cell_idx(x, y, z);
        if (z == 0 || (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12))) {
            spec_below[i] = -1;
        } else {
            spec_below[i] = cell_idx(x, y, z - 1);
        }
    }

    uint8_t btype[NCELLS];
    int16_t bhp[NCELLS];
    long total_waves = 0;
    long total_waves_sq = 0;
    long total_coins_left = 0;
    int ram_deaths = 0, boulder_deaths = 0, survived_all = 0, out_of_coins = 0;

    const int dx6[6] = {0, 1, -1, 0, 0, 0};
    const int dy6[6] = {0, 0, 0, 1, -1, 0};
    const int dz6[6] = {1, 0, 0, 0, 0, -1};

    for (int s = 0; s < bank->num_sieges; s++) {
        memcpy(btype, init_btype, sizeof(btype));
        memcpy(bhp, init_bhp, sizeof(bhp));
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        int death_type = -1;

        for (int w = 0; w < MAX_WAVES; w++) {
            uint32_t sh_begin = bank->sieges[s].shot_start[w];
            uint32_t sh_end   = bank->sieges[s].shot_start[w + 1];

            for (uint32_t si = sh_begin; si < sh_end; si++) {
                const Shot *sh = &bank->shots[si];
                const uint16_t *path = &bank->cell_pool[sh->offset];
                int plen = sh->len;

                if (sh->type == 0 || sh->type == 2) {
                    int dmg = sh->dmg;
                    for (int pi = 0; pi < plen && dmg > 0; pi++) {
                        int cid = path[pi];
                        int z = cid / (NX * NY);
                        int rem = cid % (NX * NY);
                        int y = rem / NX;
                        int x = rem % NX;

                        if (is_core(x, y, z)) {
                            core_hp -= dmg;
                            if (core_hp <= 0) death_type = sh->type;
                            break;
                        }
                        if (btype[cid] != 0) {
                            if (bhp[cid] > dmg) {
                                bhp[cid] -= (int16_t)dmg;
                                dmg = 0;
                                break;
                            } else {
                                dmg -= bhp[cid];
                                btype[cid] = 0;
                                bhp[cid] = 0;
                                if (max_z >= 1 && x >= z1_x0 && x <= z1_x1 && y >= z1_y0 && y <= z1_y1) {
                                    enforce_support_fast(btype, bhp, 1, max_z, z1_x0, z1_x1, z1_y0, z1_y1);
                                }
                            }
                        }
                    }
                    if (core_hp <= 0) break;
                } else {
                    for (int pi = 0; pi < plen; pi++) {
                        int cid = path[pi];
                        int z = cid / (NX * NY);
                        int rem = cid % (NX * NY);
                        int y = rem / NX;
                        int x = rem % NX;
                        if (is_core(x, y, z)) {
                            break;
                        }
                        uint8_t bt = btype[cid];
                        if (bt != 0) {
                            if (bt == 1) {
                                int q[8];
                                int nb = 0, qh = 0, qt = 0;
                                nb++;
                                q[qt++] = cid;
                                btype[cid] = 0;
                                bhp[cid] = 0;

                                while (qh < qt && nb < 8) {
                                    int u = q[qh++];
                                    int uz = u / (NX * NY);
                                    int urem = u % (NX * NY);
                                    int uy = urem / NX;
                                    int ux = urem % NX;

                                    for (int d = 0; d < 6; d++) {
                                        int vx = ux + dx6[d];
                                        int vy = uy + dy6[d];
                                        int vz = uz + dz6[d];
                                        if (vx < 0 || vx >= NX || vy < 0 || vy >= NY || vz < 0 || vz >= NZ) continue;
                                        int vcid = cell_idx(vx, vy, vz);
                                        if (btype[vcid] == 1) {
                                            btype[vcid] = 0;
                                            bhp[vcid] = 0;
                                            nb++;
                                            q[qt++] = vcid;
                                            if (nb == 8) break;
                                        }
                                    }
                                }
                                if (max_z >= 1) {
                                    enforce_support_fast(btype, bhp, 1, max_z, z1_x0, z1_x1, z1_y0, z1_y1);
                                }
                            }
                            break;
                        }
                    }
                }
            }

            if (core_hp <= 0) break;
            survived = w + 1;

            if (coins > 0 && survived < MAX_WAVES) {
                for (int i = 0; i < nblocks; i++) {
                    int cid = spec_cid[i];
                    if (btype[cid] == 0) {
                        uint8_t t = blocks[i].type;
                        int c = BLOCK_COST[t];
                        if (coins >= c) {
                            int below = spec_below[i];
                            if (below == -1 || btype[below] != 0) {
                                coins -= c;
                                btype[cid] = t;
                                bhp[cid] = (int16_t)BLOCK_HP[t];
                            }
                        }
                    }
                }
            }
        }

        if (out_scores) out_scores[s] = survived;
        total_waves += survived;
        total_waves_sq += (long)survived * (long)survived;
        total_coins_left += coins;
        if (death_type == 2) ram_deaths++;
        else if (death_type == 0) boulder_deaths++;
        else survived_all++;
        if (death_type != -1 && coins < 3) out_of_coins++;
    }

    free(spec_cid);
    free(spec_below);
    double mean = (double)total_waves / (double)bank->num_sieges;
    if (diag) {
        diag->mean_waves = mean;
        double var = ((double)total_waves_sq / bank->num_sieges) - mean * mean;
        diag->se_waves = (var > 0.0) ? sqrt(var / bank->num_sieges) : 0.0;
        diag->mean_coins_left = (double)total_coins_left / (double)bank->num_sieges;
        diag->ram_deaths = ram_deaths;
        diag->boulder_deaths = boulder_deaths;
        diag->survived_all = survived_all;
        diag->out_of_coins = out_of_coins;
    }
    return mean;
}

double evaluate_fort(const SimBank *bank, const BlockSpec *blocks, int nblocks, int *out_scores) {
    return evaluate_fort_diag(bank, blocks, nblocks, out_scores, NULL);
}
