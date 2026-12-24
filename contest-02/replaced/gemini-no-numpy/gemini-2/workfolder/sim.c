#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define NX 24
#define NY 24
#define NZ 10
#define NCELLS (NX * NY * NZ)

#define BLK_EMPTY 0
#define BLK_WOOD  1
#define BLK_STONE 2
#define BLK_IRON  3

static const int BLK_COST[4] = {0, 1, 3, 14};
static const int BLK_HP[4]   = {0, 30, 80, 240};

static inline int cell_idx(int x, int y, int z) {
    return (z * NY + y) * NX + x;
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline int is_forbidden_ground(int x, int y, int z) {
    return (z == 0) && (x >= 9 && x <= 14) && (y >= 9 && y <= 14);
}

typedef struct {
    int x, y, z, type;
} BlockSpec;

/* Support check using 0-1 BFS (buckets dist 0, 1, 2).
   Start at z=0 blocks and on-top-of-core blocks (x in 11..12, y in 11..12, z == 2) with dist = 0.
   Up (+z) costs 0; sideways (+-x, +-y) costs 1. Never downward.
   Removes any block with dist > 2. Returns number of removed blocks. */
static int enforce_support(uint8_t *type_grid, int16_t *hp_grid, int remove_unsupported) {
    uint8_t dist[NCELLS];
    memset(dist, 255, sizeof(dist));

    int q0[NCELLS], q1[NCELLS], q2[NCELLS];
    int n0 = 0, n1 = 0, n2 = 0;

    for (int y = 0; y < NY; y++) {
        for (int x = 0; x < NX; x++) {
            int idx0 = cell_idx(x, y, 0);
            if (type_grid[idx0] != BLK_EMPTY) {
                dist[idx0] = 0;
                q0[n0++] = idx0;
            }
        }
    }
    for (int y = 11; y <= 12; y++) {
        for (int x = 11; x <= 12; x++) {
            int idx2 = cell_idx(x, y, 2);
            if (type_grid[idx2] != BLK_EMPTY && dist[idx2] > 0) {
                dist[idx2] = 0;
                q0[n0++] = idx2;
            }
        }
    }

    int *qs[3] = {q0, q1, q2};
    int *ns[3] = {&n0, &n1, &n2};

    for (int d = 0; d <= 2; d++) {
        int *q = qs[d];
        int head = 0;
        while (head < *ns[d]) {
            int u = q[head++];
            int x = u % NX;
            int tmp = u / NX;
            int y = tmp % NY;
            int z = tmp / NY;

            // Straight up: cost 0
            if (z + 1 < NZ) {
                int v = u + NX * NY;
                if (type_grid[v] != BLK_EMPTY && dist[v] > d) {
                    dist[v] = (uint8_t)d;
                    q[(*ns[d])++] = v;
                }
            }
            // Sideways: cost 1
            if (d < 2) {
                int nd = d + 1;
                if (x + 1 < NX) {
                    int v = u + 1;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
                if (x - 1 >= 0) {
                    int v = u - 1;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
                if (y + 1 < NY) {
                    int v = u + NX;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
                if (y - 1 >= 0) {
                    int v = u - NX;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
            }
        }
    }

    int removed = 0;
    for (int i = 0; i < NCELLS; i++) {
        if (type_grid[i] != BLK_EMPTY && dist[i] > 2) {
            removed++;
            if (remove_unsupported) {
                type_grid[i] = BLK_EMPTY;
                hp_grid[i] = 0;
            }
        }
    }
    return removed;
}

/* Fast active-bbox support check during simulation */
static void enforce_support_bbox(uint8_t *type_grid, int16_t *hp_grid,
                                 int min_x, int max_x, int min_y, int max_y, int max_z) {
    uint8_t dist[NCELLS];
    // Only clear within bbox
    for (int z = 0; z <= max_z; z++) {
        int zoff = z * NY * NX;
        for (int y = min_y; y <= max_y; y++) {
            memset(dist + zoff + y * NX + min_x, 255, (size_t)(max_x - min_x + 1));
        }
    }

    int q0[NCELLS], q1[NCELLS], q2[NCELLS];
    int n0 = 0, n1 = 0, n2 = 0;

    for (int y = min_y; y <= max_y; y++) {
        int row = y * NX;
        for (int x = min_x; x <= max_x; x++) {
            int idx0 = row + x;
            if (type_grid[idx0] != BLK_EMPTY) {
                dist[idx0] = 0;
                q0[n0++] = idx0;
            }
        }
    }
    if (max_z >= 2) {
        for (int y = 11; y <= 12; y++) {
            if (y < min_y || y > max_y) continue;
            for (int x = 11; x <= 12; x++) {
                if (x < min_x || x > max_x) continue;
                int idx2 = cell_idx(x, y, 2);
                if (type_grid[idx2] != BLK_EMPTY && dist[idx2] > 0) {
                    dist[idx2] = 0;
                    q0[n0++] = idx2;
                }
            }
        }
    }

    int *qs[3] = {q0, q1, q2};
    int *ns[3] = {&n0, &n1, &n2};

    for (int d = 0; d <= 2; d++) {
        int *q = qs[d];
        int head = 0;
        while (head < *ns[d]) {
            int u = q[head++];
            int x = u % NX;
            int tmp = u / NX;
            int y = tmp % NY;
            int z = tmp / NY;

            if (z + 1 <= max_z) {
                int v = u + NX * NY;
                if (type_grid[v] != BLK_EMPTY && dist[v] > d) {
                    dist[v] = (uint8_t)d;
                    q[(*ns[d])++] = v;
                }
            }
            if (d < 2) {
                int nd = d + 1;
                if (x + 1 <= max_x) {
                    int v = u + 1;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
                if (x - 1 >= min_x) {
                    int v = u - 1;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
                if (y + 1 <= max_y) {
                    int v = u + NX;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
                if (y - 1 >= min_y) {
                    int v = u - NX;
                    if (type_grid[v] != BLK_EMPTY && dist[v] > nd) {
                        dist[v] = (uint8_t)nd;
                        qs[nd][(*ns[nd])++] = v;
                    }
                }
            }
        }
    }

    for (int z = 0; z <= max_z; z++) {
        int zoff = z * NY * NX;
        for (int y = min_y; y <= max_y; y++) {
            int row = zoff + y * NX;
            for (int x = min_x; x <= max_x; x++) {
                int i = row + x;
                if (type_grid[i] != BLK_EMPTY && dist[i] > 2) {
                    type_grid[i] = BLK_EMPTY;
                    hp_grid[i] = 0;
                }
            }
        }
    }
}

int validate_fort(const BlockSpec *blocks, int n_blocks, int *out_cost) {
    uint8_t type_grid[NCELLS];
    int16_t hp_grid[NCELLS];
    memset(type_grid, 0, sizeof(type_grid));
    memset(hp_grid, 0, sizeof(hp_grid));

    int cost = 0;
    for (int i = 0; i < n_blocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (x < 0 || x >= NX || y < 0 || y >= NY || z < 0 || z >= NZ) return 1; // outside grid
        if (t < 1 || t > 3) return 2; // unknown type
        if (is_core(x, y, z)) return 3; // inside core
        if (is_forbidden_ground(x, y, z)) return 4; // forbidden ground around core
        int idx = cell_idx(x, y, z);
        if (type_grid[idx] != BLK_EMPTY) return 5; // duplicate cell
        type_grid[idx] = (uint8_t)t;
        hp_grid[idx] = (int16_t)BLK_HP[t];
        cost += BLK_COST[t];
    }
    if (out_cost) *out_cost = cost;
    if (cost > 1000) return 6; // over budget
    int unsup = enforce_support(type_grid, hp_grid, 0);
    if (unsup > 0) return 7; // unsupported block
    return 0;
}

/* PRNG: xoshiro256** */
typedef struct {
    uint64_t s[4];
} Rng;

static uint64_t splitmix64(uint64_t *x) {
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void rng_seed(Rng *r, uint64_t seed) {
    for (int i = 0; i < 4; i++) r->s[i] = splitmix64(&seed);
}

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static inline uint64_t rng_u64(Rng *r) {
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

static inline double rng_uniform01(Rng *r) {
    return (rng_u64(r) >> 11) * 0x1.0p-53;
}

static inline double rng_uniform(Rng *r, double lo, double hi) {
    return lo + (hi - lo) * rng_uniform01(r);
}

static void rng_normal2(Rng *r, double std, double *n1, double *n2) {
    double u1 = rng_uniform01(r);
    if (u1 < 1e-15) u1 = 1e-15;
    double u2 = rng_uniform01(r);
    double rad = std * sqrt(-2.0 * log(u1));
    double th = 2.0 * M_PI * u2;
    *n1 = rad * cos(th);
    *n2 = rad * sin(th);
}

static void random_edge_point(Rng *r, double *x0, double *y0) {
    int edge = (int)(rng_u64(r) & 3ULL);
    double p = rng_uniform(r, 0.5, 23.5);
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

/* Trace parabola (x0 + dx*t, y0 + dy*t, a*t^2 + b*t + 0.5) into cell indices.
   Stops once path enters a core cell (storing the core cell as the final entry) or hits ground / leaves grid. */
static int trace_arc(double x0, double y0, double xt, double yt, double h_mid, uint16_t *out_cells, int max_out) {
    double dx = xt - x0;
    double dy = yt - y0;
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;

    // Positive root of a*t^2 + b*t + c = 0 (since a < 0, c = 0.5 > 0)
    double disc = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc)) / (2.0 * a);

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(dx) > 1e-12) {
        for (int ix = 0; ix <= NX; ix++) {
            double t = ((double)ix - x0) / dx;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        for (int iy = 0; iy <= NY; iy++) {
            double t = ((double)iy - y0) / dy;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    for (int iz = 1; iz <= NZ; iz++) {
        double cc = c - (double)iz;
        double d = b * b - 4.0 * a * cc;
        if (d > 0.0) {
            double sd = sqrt(d);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > 0.0 && t1 < t_end) ts[nt++] = t1;
            if (t2 > 0.0 && t2 < t_end) ts[nt++] = t2;
        }
    }

    qsort(ts, (size_t)nt, sizeof(double), cmp_double);

    int n_out = 0;
    int prev_cell = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double x = x0 + dx * tm;
        double y = y0 + dy * tm;
        double z = (a * tm + b) * tm + c;
        if (x < 0.0 || x >= (double)NX || y < 0.0 || y >= (double)NY || z < 0.0) break;
        int ix = (int)floor(x);
        int iy = (int)floor(y);
        int iz = (int)floor(z);
        if (ix < 0 || ix >= NX || iy < 0 || iy >= NY) break;
        if (iz >= NZ) continue; // above grid (rare/impossible since h_mid <= 9 -> z_max <= 9.002)
        int cidx = cell_idx(ix, iy, iz);
        if (cidx != prev_cell && n_out < max_out) {
            out_cells[n_out++] = (uint16_t)cidx;
            prev_cell = cidx;
            if (is_core(ix, iy, iz)) break; // hits core and stops
        }
    }
    return n_out;
}

static int trace_ram(double x0, double y0, double xt, double yt, uint16_t *out_cells, int max_out) {
    double dx = xt - x0;
    double dy = yt - y0;
    double t_end = 2.0; // reaches core around t=1.0, stop once core is entered

    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(dx) > 1e-12) {
        for (int ix = 0; ix <= NX; ix++) {
            double t = ((double)ix - x0) / dx;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    if (fabs(dy) > 1e-12) {
        for (int iy = 0; iy <= NY; iy++) {
            double t = ((double)iy - y0) / dy;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }

    qsort(ts, (size_t)nt, sizeof(double), cmp_double);

    int n_out = 0;
    int prev_cell = -1;
    for (int i = 0; i + 1 < nt; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double x = x0 + dx * tm;
        double y = y0 + dy * tm;
        if (x < 0.0 || x >= (double)NX || y < 0.0 || y >= (double)NY) break;
        int ix = (int)floor(x);
        int iy = (int)floor(y);
        int cidx = cell_idx(ix, iy, 0);
        if (cidx != prev_cell && n_out < max_out) {
            out_cells[n_out++] = (uint16_t)cidx;
            prev_cell = cidx;
            if (is_core(ix, iy, 0)) break;
        }
    }
    return n_out;
}

#define SHOT_BOULDER 1
#define SHOT_FIRE    2
#define SHOT_RAM     3

typedef struct {
    uint8_t kind;
    uint8_t n_cells;
    uint16_t dmg;
    uint32_t offset;
} PreShot;

typedef struct {
    uint32_t shot_start[41]; // wave 1..40: [shot_start[w-1], shot_start[w])
} PreSiege;

typedef struct {
    int n_sieges;
    PreSiege *sieges;
    PreShot *shots;
    uint16_t *cells;
    size_t n_shots;
    size_t n_cells;
} SiegeBank;

static SiegeBank g_bank = {0, NULL, NULL, NULL, 0, 0};

void free_bank(void) {
    free(g_bank.sieges);
    free(g_bank.shots);
    free(g_bank.cells);
    memset(&g_bank, 0, sizeof(g_bank));
}

void init_bank(int n_sieges, uint64_t base_seed) {
    free_bank();
    // Exact shots per siege: 980 boulders + 420 fire + 26 rams = 1426
    size_t max_shots = (size_t)n_sieges * 1426ULL;
    size_t max_cells = max_shots * 44ULL;

    g_bank.n_sieges = n_sieges;
    g_bank.sieges = (PreSiege *)malloc((size_t)n_sieges * sizeof(PreSiege));
    g_bank.shots  = (PreShot *)malloc(max_shots * sizeof(PreShot));
    g_bank.cells  = (uint16_t *)malloc(max_cells * sizeof(uint16_t));

    size_t s_idx = 0;
    size_t c_idx = 0;

    uint8_t mix_kinds[128];
    uint16_t tmp_cells[64];

    for (int s = 0; s < n_sieges; s++) {
        Rng rng;
        rng_seed(&rng, base_seed + (uint64_t)s * 1000003ULL);
        for (int w = 1; w <= 40; w++) {
            g_bank.sieges[s].shot_start[w - 1] = (uint32_t)s_idx;
            int nb = 4 + w;
            int nf = (w % 2 == 0) ? w : 0;
            int nmix = nb + nf;
            for (int i = 0; i < nb; i++) mix_kinds[i] = SHOT_BOULDER;
            for (int i = 0; i < nf; i++) mix_kinds[nb + i] = SHOT_FIRE;
            // Fisher-Yates shuffle
            for (int i = nmix - 1; i > 0; i--) {
                int j = (int)(rng_u64(&rng) % (uint64_t)(i + 1));
                uint8_t t = mix_kinds[i];
                mix_kinds[i] = mix_kinds[j];
                mix_kinds[j] = t;
            }
            for (int i = 0; i < nmix; i++) {
                double x0, y0, ex, ey;
                random_edge_point(&rng, &x0, &y0);
                double h_mid = rng_uniform(&rng, 3.0, 9.0);
                if (mix_kinds[i] == SHOT_BOULDER) {
                    rng_normal2(&rng, 1.6, &ex, &ey);
                    int nc = trace_arc(x0, y0, 12.0 + ex, 12.0 + ey, h_mid, tmp_cells, 64);
                    g_bank.shots[s_idx].kind = SHOT_BOULDER;
                    g_bank.shots[s_idx].n_cells = (uint8_t)nc;
                    g_bank.shots[s_idx].dmg = (uint16_t)(60 + 6 * w);
                    g_bank.shots[s_idx].offset = (uint32_t)c_idx;
                    memcpy(g_bank.cells + c_idx, tmp_cells, (size_t)nc * sizeof(uint16_t));
                    c_idx += (size_t)nc;
                    s_idx++;
                } else {
                    rng_normal2(&rng, 2.4, &ex, &ey);
                    int nc = trace_arc(x0, y0, 12.0 + ex, 12.0 + ey, h_mid, tmp_cells, 64);
                    g_bank.shots[s_idx].kind = SHOT_FIRE;
                    g_bank.shots[s_idx].n_cells = (uint8_t)nc;
                    g_bank.shots[s_idx].dmg = 0;
                    g_bank.shots[s_idx].offset = (uint32_t)c_idx;
                    memcpy(g_bank.cells + c_idx, tmp_cells, (size_t)nc * sizeof(uint16_t));
                    c_idx += (size_t)nc;
                    s_idx++;
                }
            }
            if (w % 3 == 0) {
                for (int r = 0; r < 2; r++) {
                    double x0, y0;
                    random_edge_point(&rng, &x0, &y0);
                    double xt = rng_uniform(&rng, 11.1, 12.9);
                    double yt = rng_uniform(&rng, 11.1, 12.9);
                    int nc = trace_ram(x0, y0, xt, yt, tmp_cells, 64);
                    g_bank.shots[s_idx].kind = SHOT_RAM;
                    g_bank.shots[s_idx].n_cells = (uint8_t)nc;
                    g_bank.shots[s_idx].dmg = (uint16_t)(200 + 20 * w);
                    g_bank.shots[s_idx].offset = (uint32_t)c_idx;
                    memcpy(g_bank.cells + c_idx, tmp_cells, (size_t)nc * sizeof(uint16_t));
                    c_idx += (size_t)nc;
                    s_idx++;
                }
            }
        }
        g_bank.sieges[s].shot_start[40] = (uint32_t)s_idx;
    }
    g_bank.n_shots = s_idx;
    g_bank.n_cells = c_idx;
}

static inline int is_core_idx(int cidx) {
    int x = cidx % NX;
    int tmp = cidx / NX;
    int y = tmp % NY;
    int z = tmp / NY;
    return is_core(x, y, z);
}

/* Precompute core cell mask and fire neighbor table for maximum speed */
static uint8_t g_is_core[NCELLS];
static uint8_t g_is_above_core[NCELLS];
static int16_t g_fire_nbr[NCELLS][6]; // up, +x, -x, +y, -y, down
static int g_tables_ready = 0;

static void ensure_tables(void) {
    if (g_tables_ready) return;
    for (int z = 0; z < NZ; z++) {
        for (int y = 0; y < NY; y++) {
            for (int x = 0; x < NX; x++) {
                int u = cell_idx(x, y, z);
                g_is_core[u] = (uint8_t)is_core(x, y, z);
                g_is_above_core[u] = (uint8_t)((z == 2) && (x == 11 || x == 12) && (y == 11 || y == 12));
                g_fire_nbr[u][0] = (z + 1 < NZ) ? (int16_t)cell_idx(x, y, z + 1) : -1; // up
                g_fire_nbr[u][1] = (x + 1 < NX) ? (int16_t)cell_idx(x + 1, y, z) : -1; // +x
                g_fire_nbr[u][2] = (x - 1 >= 0) ? (int16_t)cell_idx(x - 1, y, z) : -1; // -x
                g_fire_nbr[u][3] = (y + 1 < NY) ? (int16_t)cell_idx(x, y + 1, z) : -1; // +y
                g_fire_nbr[u][4] = (y - 1 >= 0) ? (int16_t)cell_idx(x, y - 1, z) : -1; // -y
                g_fire_nbr[u][5] = (z - 1 >= 0) ? (int16_t)cell_idx(x, y, z - 1) : -1; // down
            }
        }
    }
    g_tables_ready = 1;
}

double eval_fort_bank(const BlockSpec *blocks, int n_blocks, int max_sieges, int *out_scores) {
    ensure_tables();
    int cost = 0;
    if (validate_fort(blocks, n_blocks, &cost) != 0) return -1.0;

    int min_x = 11, max_x = 12, min_y = 11, max_y = 12, max_z = 0;
    uint16_t b_idx[1024];
    uint8_t  b_type[1024];
    uint8_t  b_z0[1024];
    int16_t  b_below[1024];

    uint8_t init_type[NCELLS];
    int16_t init_hp[NCELLS];
    memset(init_type, 0, sizeof(init_type));
    memset(init_hp, 0, sizeof(init_hp));

    for (int i = 0; i < n_blocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (z >= 1) {
            if (x < min_x) min_x = x;
            if (x > max_x) max_x = x;
            if (y < min_y) min_y = y;
            if (y > max_y) max_y = y;
            if (z > max_z) max_z = z;
        }
        int idx = cell_idx(x, y, z);
        b_idx[i] = (uint16_t)idx;
        b_type[i] = (uint8_t)t;
        b_z0[i] = (uint8_t)(z == 0 || g_is_above_core[idx]);
        b_below[i] = (z > 0) ? (int16_t)(idx - NX * NY) : -1;
        init_type[idx] = (uint8_t)t;
        init_hp[idx] = (int16_t)BLK_HP[t];
    }

    int ns = g_bank.n_sieges;
    if (max_sieges > 0 && max_sieges < ns) ns = max_sieges;

    uint8_t type_grid[NCELLS];
    int16_t hp_grid[NCELLS];
    uint8_t fire_vis[NCELLS];
    memset(fire_vis, 0, sizeof(fire_vis));

    long total_waves = 0;

    for (int s = 0; s < ns; s++) {
        memcpy(type_grid, init_type, sizeof(type_grid));
        memcpy(hp_grid, init_hp, sizeof(hp_grid));
        int coins = 1000 - cost;
        int core_hp = 100;
        int survived = 0;

        const PreSiege *ps = &g_bank.sieges[s];
        for (int w = 1; w <= 40; w++) {
            uint32_t st = ps->shot_start[w - 1];
            uint32_t en = ps->shot_start[w];
            for (uint32_t k = st; k < en; k++) {
                const PreShot *sh = &g_bank.shots[k];
                const uint16_t *path = g_bank.cells + sh->offset;
                int nc = sh->n_cells;
                if (sh->kind == SHOT_FIRE) {
                    for (int p = 0; p < nc; p++) {
                        int c = path[p];
                        if (g_is_core[c]) break; // core stops fire pot with no effect
                        uint8_t t = type_grid[c];
                        if (t != BLK_EMPTY) {
                            if (t == BLK_WOOD) {
                                int fq[8];
                                int fh = 0, ft = 0;
                                fq[ft++] = c;
                                fire_vis[c] = 1;
                                while (fh < ft) {
                                    int u = fq[fh++];
                                    if (ft < 8) {
                                        for (int dir = 0; dir < 6; dir++) {
                                            int v = g_fire_nbr[u][dir];
                                            if (v >= 0 && type_grid[v] == BLK_WOOD && !fire_vis[v]) {
                                                fire_vis[v] = 1;
                                                fq[ft++] = v;
                                                if (ft == 8) break;
                                            }
                                        }
                                    }
                                }
                                int need_sup = 0;
                                for (int i = 0; i < ft; i++) {
                                    int u = fq[i];
                                    fire_vis[u] = 0;
                                    type_grid[u] = BLK_EMPTY;
                                    hp_grid[u] = 0;
                                    if (u >= NX * NY || type_grid[u + NX * NY] != BLK_EMPTY) need_sup = 1;
                                }
                                if (max_z >= 1 && need_sup)
                                    enforce_support_bbox(type_grid, hp_grid, min_x, max_x, min_y, max_y, max_z);
                            }
                            break; // only first block on path matters
                        }
                    }
                } else {
                    int dmg = sh->dmg;
                    for (int p = 0; p < nc && dmg > 0; p++) {
                        int c = path[p];
                        if (g_is_core[c]) {
                            core_hp -= dmg;
                            break;
                        }
                        if (type_grid[c] != BLK_EMPTY) {
                            if (hp_grid[c] > dmg) {
                                hp_grid[c] = (int16_t)(hp_grid[c] - dmg);
                                dmg = 0;
                            } else {
                                dmg -= hp_grid[c];
                                type_grid[c] = BLK_EMPTY;
                                hp_grid[c] = 0;
                                if (max_z >= 1 && (c >= NX * NY || type_grid[c + NX * NY] != BLK_EMPTY))
                                    enforce_support_bbox(type_grid, hp_grid, min_x, max_x, min_y, max_y, max_z);
                            }
                        }
                    }
                    if (core_hp <= 0) break;
                }
            }
            if (core_hp <= 0) break;
            survived = w;

            // End-of-wave repair walk
            if (coins > 0 && w < 40) {
                for (int i = 0; i < n_blocks; i++) {
                    int idx = b_idx[i];
                    if (type_grid[idx] == BLK_EMPTY) {
                        uint8_t t = b_type[i];
                        int bc = BLK_COST[t];
                        if (coins >= bc) {
                            if (b_z0[i] || type_grid[b_below[i]] != BLK_EMPTY) {
                                type_grid[idx] = t;
                                hp_grid[idx] = (int16_t)BLK_HP[t];
                                coins -= bc;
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

    return (double)total_waves / (double)ns;
}

typedef struct {
    double mean_waves;
    double avg_coins_at_death;
    double avg_burned_wood;
    double avg_ram_core_dmg;
    double avg_boulder_core_dmg;
    int ram_deaths;
    int boulder_deaths;
    int core_top_boulder_hits;   // entered core from z=2
    int core_z1_boulder_hits;    // entered core at z=1 from side
    int core_z0_boulder_hits;    // entered core at z=0 from side
    int wave_hist[42];
} DiagStats;

void diagnose_fort_bank(const BlockSpec *blocks, int n_blocks, int max_sieges, DiagStats *st_out) {
    ensure_tables();
    memset(st_out, 0, sizeof(*st_out));
    int cost = 0;
    if (validate_fort(blocks, n_blocks, &cost) != 0) {
        st_out->mean_waves = -1.0;
        return;
    }

    int min_x = 11, max_x = 12, min_y = 11, max_y = 12, max_z = 0;
    uint16_t b_idx[1024];
    uint8_t  b_type[1024];
    uint8_t  b_z0[1024];
    int16_t  b_below[1024];

    uint8_t init_type[NCELLS];
    int16_t init_hp[NCELLS];
    memset(init_type, 0, sizeof(init_type));
    memset(init_hp, 0, sizeof(init_hp));

    for (int i = 0; i < n_blocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
        if (z >= 1) {
            if (x < min_x) min_x = x;
            if (x > max_x) max_x = x;
            if (y < min_y) min_y = y;
            if (y > max_y) max_y = y;
            if (z > max_z) max_z = z;
        }
        int idx = cell_idx(x, y, z);
        b_idx[i] = (uint16_t)idx;
        b_type[i] = (uint8_t)t;
        b_z0[i] = (uint8_t)(z == 0 || g_is_above_core[idx]);
        b_below[i] = (z > 0) ? (int16_t)(idx - NX * NY) : -1;
        init_type[idx] = (uint8_t)t;
        init_hp[idx] = (int16_t)BLK_HP[t];
    }

    int ns = g_bank.n_sieges;
    if (max_sieges > 0 && max_sieges < ns) ns = max_sieges;

    uint8_t type_grid[NCELLS];
    int16_t hp_grid[NCELLS];
    uint8_t fire_vis[NCELLS];
    memset(fire_vis, 0, sizeof(fire_vis));

    long total_waves = 0;
    long total_coins_left = 0;
    long total_burned = 0;
    long total_ram_dmg = 0;
    long total_boulder_dmg = 0;

    for (int s = 0; s < ns; s++) {
        memcpy(type_grid, init_type, sizeof(type_grid));
        memcpy(hp_grid, init_hp, sizeof(init_hp));
        int coins = 1000 - cost;
        int core_hp = 100;
        int survived = 0;

        const PreSiege *ps = &g_bank.sieges[s];
        for (int w = 1; w <= 40; w++) {
            uint32_t st = ps->shot_start[w - 1];
            uint32_t en = ps->shot_start[w];
            for (uint32_t k = st; k < en; k++) {
                const PreShot *sh = &g_bank.shots[k];
                const uint16_t *path = g_bank.cells + sh->offset;
                int nc = sh->n_cells;
                if (sh->kind == SHOT_FIRE) {
                    for (int p = 0; p < nc; p++) {
                        int c = path[p];
                        if (g_is_core[c]) break;
                        uint8_t t = type_grid[c];
                        if (t != BLK_EMPTY) {
                            if (t == BLK_WOOD) {
                                int fq[8];
                                int fh = 0, ft = 0;
                                fq[ft++] = c;
                                fire_vis[c] = 1;
                                while (fh < ft) {
                                    int u = fq[fh++];
                                    if (ft < 8) {
                                        for (int dir = 0; dir < 6; dir++) {
                                            int v = g_fire_nbr[u][dir];
                                            if (v >= 0 && type_grid[v] == BLK_WOOD && !fire_vis[v]) {
                                                fire_vis[v] = 1;
                                                fq[ft++] = v;
                                                if (ft == 8) break;
                                            }
                                        }
                                    }
                                }
                                total_burned += ft;
                                int need_sup = 0;
                                for (int i = 0; i < ft; i++) {
                                    int u = fq[i];
                                    fire_vis[u] = 0;
                                    type_grid[u] = BLK_EMPTY;
                                    hp_grid[u] = 0;
                                    if (u >= NX * NY || type_grid[u + NX * NY] != BLK_EMPTY) need_sup = 1;
                                }
                                if (max_z >= 1 && need_sup)
                                    enforce_support_bbox(type_grid, hp_grid, min_x, max_x, min_y, max_y, max_z);
                            }
                            break;
                        }
                    }
                } else {
                    int dmg = sh->dmg;
                    for (int p = 0; p < nc && dmg > 0; p++) {
                        int c = path[p];
                        if (g_is_core[c]) {
                            int applied = (dmg > core_hp) ? core_hp : dmg;
                            if (sh->kind == SHOT_RAM) {
                                total_ram_dmg += applied;
                            } else {
                                total_boulder_dmg += applied;
                                int prev = (p > 0) ? path[p - 1] : c;
                                int pz = prev / (NX * NY);
                                if (pz >= 2) st_out->core_top_boulder_hits++;
                                else if (pz == 1) st_out->core_z1_boulder_hits++;
                                else st_out->core_z0_boulder_hits++;
                            }
                            core_hp -= dmg;
                            if (core_hp <= 0) {
                                if (sh->kind == SHOT_RAM) st_out->ram_deaths++;
                                else st_out->boulder_deaths++;
                            }
                            break;
                        }
                        if (type_grid[c] != BLK_EMPTY) {
                            if (hp_grid[c] > dmg) {
                                hp_grid[c] = (int16_t)(hp_grid[c] - dmg);
                                dmg = 0;
                            } else {
                                dmg -= hp_grid[c];
                                type_grid[c] = BLK_EMPTY;
                                hp_grid[c] = 0;
                                if (max_z >= 1 && (c >= NX * NY || type_grid[c + NX * NY] != BLK_EMPTY))
                                    enforce_support_bbox(type_grid, hp_grid, min_x, max_x, min_y, max_y, max_z);
                            }
                        }
                    }
                    if (core_hp <= 0) break;
                }
            }
            if (core_hp <= 0) break;
            survived = w;

            if (coins > 0 && w < 40) {
                for (int i = 0; i < n_blocks; i++) {
                    int idx = b_idx[i];
                    if (type_grid[idx] == BLK_EMPTY) {
                        uint8_t t = b_type[i];
                        int bc = BLK_COST[t];
                        if (coins >= bc) {
                            if (b_z0[i] || type_grid[b_below[i]] != BLK_EMPTY) {
                                type_grid[idx] = t;
                                hp_grid[idx] = (int16_t)BLK_HP[t];
                                coins -= bc;
                                if (coins == 0) break;
                            }
                        }
                    }
                }
            }
        }
        st_out->wave_hist[survived]++;
        total_waves += survived;
        total_coins_left += coins;
    }

    st_out->mean_waves = (double)total_waves / (double)ns;
    st_out->avg_coins_at_death = (double)total_coins_left / (double)ns;
    st_out->avg_burned_wood = (double)total_burned / (double)ns;
    st_out->avg_ram_core_dmg = (double)total_ram_dmg / (double)ns;
    st_out->avg_boulder_core_dmg = (double)total_boulder_dmg / (double)ns;
}

