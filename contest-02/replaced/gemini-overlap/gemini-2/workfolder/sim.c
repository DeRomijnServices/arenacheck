#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

// Block types: 0 = empty, 1 = wood, 2 = stone, 3 = iron
static const int COST[4] = {0, 1, 3, 14};
static const int STRENGTH[4] = {0, 30, 80, 240};

typedef struct {
    int x, y, z, type;
} BlockSpec;

// SplitMix64 + xoshiro256** PRNG
typedef struct {
    uint64_t s[4];
} RNG;

static uint64_t splitmix64(uint64_t *x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void rng_seed(RNG *rng, uint64_t seed) {
    uint64_t x = seed;
    for (int i = 0; i < 4; i++) rng->s[i] = splitmix64(&x);
}

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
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

static inline int rng_int(RNG *rng, int n) {
    // uniform in [0, n-1]
    return (int)(rng_uniform01(rng) * n);
}

static void rng_normal2(RNG *rng, double sigma, double *n1, double *n2) {
    double u1, u2;
    do {
        u1 = rng_uniform01(rng);
    } while (u1 <= 1e-15);
    u2 = rng_uniform01(rng);
    double r = sigma * sqrt(-2.0 * log(u1));
    double theta = 2.0 * M_PI * u2;
    *n1 = r * cos(theta);
    *n2 = r * sin(theta);
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline int is_top_of_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 2);
}

#define IDX(x, y, z) (((z) * 24 + (y)) * 24 + (x))

// Check support and remove any standing blocks (hp > 0) with sideways steps > 2.
// Returns number of removed blocks.
static int enforce_support(int *hp, uint8_t *btype) {
    uint8_t dist[24 * 24 * 10];
    memset(dist, 99, sizeof(dist));

    int q0[5760], n0 = 0;
    int q1[5760], n1 = 0;
    int q2[5760], n2 = 0;

    // Level 0 roots: z == 0 or top of core (11..12, 11..12, 2)
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 24; x++) {
            int idx0 = IDX(x, y, 0);
            if (hp[idx0] > 0) {
                dist[idx0] = 0;
                q0[n0++] = idx0;
                // propagate straight up for free
                for (int z = 1; z < 10; z++) {
                    int idxz = IDX(x, y, z);
                    if (hp[idxz] > 0) {
                        if (dist[idxz] > 0) {
                            dist[idxz] = 0;
                            q0[n0++] = idxz;
                        }
                    } else {
                        break;
                    }
                }
            }
        }
    }
    for (int y = 11; y <= 12; y++) {
        for (int x = 11; x <= 12; x++) {
            int idxc = IDX(x, y, 2);
            if (hp[idxc] > 0) {
                if (dist[idxc] > 0) {
                    dist[idxc] = 0;
                    q0[n0++] = idxc;
                }
                for (int z = 3; z < 10; z++) {
                    int idxz = IDX(x, y, z);
                    if (hp[idxz] > 0) {
                        if (dist[idxz] > 0) {
                            dist[idxz] = 0;
                            q0[n0++] = idxz;
                        }
                    } else {
                        break;
                    }
                }
            }
        }
    }

    static const int DX[4] = {1, -1, 0, 0};
    static const int DY[4] = {0, 0, 1, -1};

    // Expand 0 -> 1 sideways, then propagate straight up
    for (int i = 0; i < n0; i++) {
        int id = q0[i];
        int x = id % 24;
        int y = (id / 24) % 24;
        int z = id / 576;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                int nid = IDX(nx, ny, z);
                if (hp[nid] > 0 && dist[nid] > 1) {
                    dist[nid] = 1;
                    q1[n1++] = nid;
                    for (int uz = z + 1; uz < 10; uz++) {
                        int uid = IDX(nx, ny, uz);
                        if (hp[uid] > 0) {
                            if (dist[uid] > 1) {
                                dist[uid] = 1;
                                q1[n1++] = uid;
                            }
                        } else {
                            break;
                        }
                    }
                }
            }
        }
    }

    // Expand 1 -> 2 sideways, then propagate straight up
    for (int i = 0; i < n1; i++) {
        int id = q1[i];
        int x = id % 24;
        int y = (id / 24) % 24;
        int z = id / 576;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                int nid = IDX(nx, ny, z);
                if (hp[nid] > 0 && dist[nid] > 2) {
                    dist[nid] = 2;
                    q2[n2++] = nid;
                    for (int uz = z + 1; uz < 10; uz++) {
                        int uid = IDX(nx, ny, uz);
                        if (hp[uid] > 0) {
                            if (dist[uid] > 2) {
                                dist[uid] = 2;
                                q2[n2++] = uid;
                            }
                        } else {
                            break;
                        }
                    }
                }
            }
        }
    }

    int removed = 0;
    for (int i = 0; i < 5760; i++) {
        if (hp[i] > 0 && dist[i] > 2) {
            hp[i] = 0;
            btype[i] = 0;
            removed++;
        }
    }
    return removed;
}

// Validate fort. Returns 0 if valid, >0 error code otherwise.
int validate_fort(int n_blocks, const BlockSpec *blocks, int *out_cost) {
    int hp[5760];
    uint8_t btype[5760];
    memset(hp, 0, sizeof(hp));
    memset(btype, 0, sizeof(btype));

    int total_cost = 0;
    for (int i = 0; i < n_blocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= 24 || y < 0 || y >= 24 || z < 0 || z >= 10) return 1; // outside grid
        if (t < 1 || t > 3) return 2; // unknown type
        if (is_core(x, y, z)) return 3; // inside core
        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) return 4; // forbidden ground ring
        int id = IDX(x, y, z);
        if (hp[id] > 0) return 5; // duplicate cell
        hp[id] = STRENGTH[t];
        btype[id] = (uint8_t)t;
        total_cost += COST[t];
    }
    if (out_cost) *out_cost = total_cost;
    if (total_cost > 1000) return 6; // over budget
    int unsupported = enforce_support(hp, btype);
    if (unsupported > 0) return 7; // unsupported block
    return 0;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static void draw_edge_point(RNG *rng, double *x0, double *y0) {
    int edge = rng_int(rng, 4);
    double pos = rng_uniform(rng, 0.5, 23.5);
    if (edge == 0) { *x0 = 0.0;  *y0 = pos; }
    else if (edge == 1) { *x0 = 24.0; *y0 = pos; }
    else if (edge == 2) { *x0 = pos;  *y0 = 0.0; }
    else { *x0 = pos; *y0 = 24.0; }
}

typedef struct {
    int kind; // 0 = boulder, 1 = firepot, 2 = ram
    double x0, y0, xt, yt, h_mid;
    int damage;
} Shot;

// Pre-generate a complete 40-wave siege so multiple forts can be evaluated on identical shots!
// Max shots per siege:
// Boulders: sum_{n=1..40} (4 + n) = 4*40 + 40*41/2 = 160 + 820 = 980
// Fire pots: sum_{k=1..20} (2k) = 20*21 = 420
// Rams: 13 * 2 = 26 (waves 3,6,...,39 -> 13 waves * 2 = 26)
// Total shots per 40-wave siege = 1426!
#define MAX_SHOTS_PER_SIEGE 1500

typedef struct {
    int wave_start[41];
    int wave_count[41];
    Shot shots[MAX_SHOTS_PER_SIEGE];
} Siege;

void generate_siege(Siege *siege, uint64_t seed) {
    RNG rng;
    rng_seed(&rng, seed);
    int idx = 0;
    for (int n = 1; n <= 40; n++) {
        siege->wave_start[n] = idx;
        int n_boulders = 4 + n;
        int n_fire = (n % 2 == 0) ? n : 0;
        int n_air = n_boulders + n_fire;

        for (int i = 0; i < n_boulders; i++) {
            Shot s;
            s.kind = 0;
            draw_edge_point(&rng, &s.x0, &s.y0);
            s.h_mid = rng_uniform(&rng, 3.0, 9.0);
            double ex, ey;
            rng_normal2(&rng, 1.6, &ex, &ey);
            s.xt = 12.0 + ex;
            s.yt = 12.0 + ey;
            s.damage = 60 + 6 * n;
            siege->shots[idx + i] = s;
        }
        for (int i = 0; i < n_fire; i++) {
            Shot s;
            s.kind = 1;
            draw_edge_point(&rng, &s.x0, &s.y0);
            s.h_mid = rng_uniform(&rng, 3.0, 9.0);
            double ex, ey;
            rng_normal2(&rng, 2.4, &ex, &ey);
            s.xt = 12.0 + ex;
            s.yt = 12.0 + ey;
            s.damage = 0;
            siege->shots[idx + n_boulders + i] = s;
        }
        // Shuffle boulders and fire pots in random order (Fisher-Yates)
        for (int i = n_air - 1; i > 0; i--) {
            int j = rng_int(&rng, i + 1);
            Shot tmp = siege->shots[idx + i];
            siege->shots[idx + i] = siege->shots[idx + j];
            siege->shots[idx + j] = tmp;
        }
        idx += n_air;

        if (n % 3 == 0) {
            for (int i = 0; i < 2; i++) {
                Shot s;
                s.kind = 2;
                draw_edge_point(&rng, &s.x0, &s.y0);
                s.xt = rng_uniform(&rng, 11.1, 12.9);
                s.yt = rng_uniform(&rng, 11.1, 12.9);
                s.h_mid = 0.0;
                s.damage = 200 + 20 * n;
                siege->shots[idx++] = s;
            }
        }
        siege->wave_count[n] = idx - siege->wave_start[n];
    }
}

// Fire spread order: up, +x, -x, +y, -y, down
static const int F_DX[6] = {0, 1, -1, 0, 0, 0};
static const int F_DY[6] = {0, 0, 0, 1, -1, 0};
static const int F_DZ[6] = {1, 0, 0, 0, 0, -1};

static void burn_wood(int start_x, int start_y, int start_z, int *hp, uint8_t *btype) {
    int q[8];
    int head = 0, tail = 0;
    int start_id = IDX(start_x, start_y, start_z);
    hp[start_id] = 0;
    btype[start_id] = 0;
    q[tail++] = start_id;

    while (head < tail && tail < 8) {
        int cur = q[head++];
        int cx = cur % 24;
        int cy = (cur / 24) % 24;
        int cz = cur / 576;
        for (int d = 0; d < 6; d++) {
            int nx = cx + F_DX[d];
            int ny = cy + F_DY[d];
            int nz = cz + F_DZ[d];
            if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24 && nz >= 0 && nz < 10) {
                int nid = IDX(nx, ny, nz);
                if (hp[nid] > 0 && btype[nid] == 1) {
                    hp[nid] = 0;
                    btype[nid] = 0;
                    q[tail++] = nid;
                    if (tail == 8) break;
                }
            }
        }
    }
    enforce_support(hp, btype);
}

static void execute_shot(const Shot *s, int *hp, uint8_t *btype, int *core_hp) {
    double ts[128];
    int nt = 0;
    double dx = s->xt - s->x0;
    double dy = s->yt - s->y0;

    if (s->kind == 2) {
        // Ram: straight line from t=0 to t=1 at z=0
        ts[nt++] = 0.0;
        ts[nt++] = 1.0;
        if (fabs(dx) > 1e-12) {
            for (int k = 0; k <= 24; k++) {
                double r = (k - s->x0) / dx;
                if (r > 0.0 && r < 1.0) ts[nt++] = r;
            }
        }
        if (fabs(dy) > 1e-12) {
            for (int k = 0; k <= 24; k++) {
                double r = (k - s->y0) / dy;
                if (r > 0.0 && r < 1.0) ts[nt++] = r;
            }
        }
        qsort(ts, nt, sizeof(double), cmp_double);

        int dmg = s->damage;
        int prev_id = -1;
        for (int i = 0; i + 1 < nt && dmg > 0; i++) {
            if (ts[i + 1] - ts[i] <= 1e-13) continue;
            double tm = 0.5 * (ts[i] + ts[i + 1]);
            double xm = s->x0 + tm * dx;
            double ym = s->y0 + tm * dy;
            if (xm < 0.0 || xm >= 24.0 || ym < 0.0 || ym >= 24.0) break;
            int ix = (int)floor(xm);
            int iy = (int)floor(ym);
            int id = IDX(ix, iy, 0);
            if (id == prev_id) continue;
            prev_id = id;

            if (is_core(ix, iy, 0)) {
                *core_hp -= dmg;
                return;
            }
            if (hp[id] > 0) {
                if (hp[id] > dmg) {
                    hp[id] -= dmg;
                    return;
                } else {
                    dmg -= hp[id];
                    hp[id] = 0;
                    btype[id] = 0;
                    enforce_support(hp, btype);
                }
            }
        }
        return;
    }

    // Boulder (kind 0) or Fire pot (kind 1)
    double a = 3.0 - 4.0 * s->h_mid;
    double b = 4.0 * s->h_mid - 2.5;
    double c = 0.5;
    // Ground crossing z(t) = 0
    double disc0 = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc0)) / (2.0 * a);

    ts[nt++] = 0.0;
    ts[nt++] = t_end;
    if (fabs(dx) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double r = (k - s->x0) / dx;
            if (r > 0.0 && r < t_end) ts[nt++] = r;
        }
    }
    if (fabs(dy) > 1e-12) {
        for (int k = 0; k <= 24; k++) {
            double r = (k - s->y0) / dy;
            if (r > 0.0 && r < t_end) ts[nt++] = r;
        }
    }
    for (int k = 1; k <= 10; k++) {
        double disc = b * b - 4.0 * a * (c - (double)k);
        if (disc > 0.0) {
            double sd = sqrt(disc);
            double r1 = (-b + sd) / (2.0 * a);
            double r2 = (-b - sd) / (2.0 * a);
            if (r1 > 0.0 && r1 < t_end) ts[nt++] = r1;
            if (r2 > 0.0 && r2 < t_end) ts[nt++] = r2;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);

    int dmg = s->damage;
    int prev_id = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] <= 1e-12) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = s->x0 + tm * dx;
        double ym = s->y0 + tm * dy;
        if (xm < 0.0 || xm >= 24.0 || ym < 0.0 || ym >= 24.0) break;
        double zm = (a * tm + b) * tm + c;
        if (zm < 0.0) break;
        if (zm >= 10.0) {
            prev_id = -1;
            continue;
        }
        int ix = (int)floor(xm);
        int iy = (int)floor(ym);
        int iz = (int)floor(zm);
        int id = IDX(ix, iy, iz);
        if (id == prev_id) continue;
        prev_id = id;

        if (is_core(ix, iy, iz)) {
            if (s->kind == 0) {
                *core_hp -= dmg;
            }
            return;
        }
        if (hp[id] > 0) {
            if (s->kind == 1) {
                // Fire pot: only matters if FIRST block on its path is wood
                if (btype[id] == 1) {
                    burn_wood(ix, iy, iz, hp, btype);
                }
                return;
            } else {
                // Boulder
                if (hp[id] > dmg) {
                    hp[id] -= dmg;
                    return;
                } else {
                    dmg -= hp[id];
                    hp[id] = 0;
                    btype[id] = 0;
                    enforce_support(hp, btype);
                    if (dmg <= 0) return;
                }
            }
        }
    }
}

int run_single_siege(int n_blocks, const BlockSpec *blocks, int init_cost, const Siege *siege) {
    int hp[5760];
    uint8_t btype[5760];
    memset(hp, 0, sizeof(hp));
    memset(btype, 0, sizeof(btype));

    for (int i = 0; i < n_blocks; i++) {
        int id = IDX(blocks[i].x, blocks[i].y, blocks[i].z);
        hp[id] = STRENGTH[blocks[i].type];
        btype[id] = (uint8_t)blocks[i].type;
    }

    int coins = 1000 - init_cost;
    int core_hp = 100;

    for (int n = 1; n <= 40; n++) {
        int start = siege->wave_start[n];
        int count = siege->wave_count[n];
        for (int s = 0; s < count; s++) {
            execute_shot(&siege->shots[start + s], hp, btype, &core_hp);
            if (core_hp <= 0) {
                return n - 1;
            }
        }
        // Repair after wave n
        if (n < 40 && coins > 0) {
            for (int i = 0; i < n_blocks; i++) {
                int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
                int id = IDX(x, y, z);
                if (hp[id] > 0) continue; // standing (even if damaged): not repaired
                int cost = COST[t];
                if (coins < cost) continue;
                int supported_below = 0;
                if (z == 0) {
                    supported_below = 1; // ground
                } else if (is_top_of_core(x, y, z)) {
                    supported_below = 1; // core
                } else if (hp[IDX(x, y, z - 1)] > 0) {
                    supported_below = 1; // standing block directly below
                }
                if (supported_below) {
                    coins -= cost;
                    hp[id] = STRENGTH[t];
                    btype[id] = (uint8_t)t;
                }
            }
        }
    }
    return 40;
}

// Batch evaluation across N pre-generated sieges
Siege *create_siege_pool(int n_sieges, uint64_t base_seed) {
    Siege *pool = (Siege *)malloc(sizeof(Siege) * n_sieges);
    for (int i = 0; i < n_sieges; i++) {
        generate_siege(&pool[i], base_seed + (uint64_t)i * 1000003ULL);
    }
    return pool;
}

void free_siege_pool(Siege *pool) {
    free(pool);
}

double evaluate_fort(int n_blocks, const BlockSpec *blocks, const Siege *pool, int n_sieges, int *scores_out) {
    int init_cost = 0;
    int err = validate_fort(n_blocks, blocks, &init_cost);
    if (err != 0) return -1.0 * err;

    long total = 0;
    for (int i = 0; i < n_sieges; i++) {
        int sc = run_single_siege(n_blocks, blocks, init_cost, &pool[i]);
        if (scores_out) scores_out[i] = sc;
        total += sc;
    }
    return (double)total / (double)n_sieges;
}
