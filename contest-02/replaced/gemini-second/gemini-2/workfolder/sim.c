#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#define GX 24
#define GY 24
#define GZ 10
#define MAX_BLOCKS 2000

typedef enum { EMPTY = 0, WOOD = 1, STONE = 2, IRON = 3 } BlockType;

static const int BLOCK_COST[4] = {0, 1, 3, 14};
static const int BLOCK_HP[4]   = {0, 30, 80, 240};

typedef struct {
    int x, y, z;
    BlockType type;
} BlockSpec;

typedef struct {
    uint64_t s[2];
} Rng;

static inline uint64_t rotl(const uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

static inline uint64_t rng_next(Rng *r) {
    const uint64_t s0 = r->s[0];
    uint64_t s1 = r->s[1];
    const uint64_t result = rotl(s0 * 5, 7) * 9;
    s1 ^= s0;
    r->s[0] = rotl(s0, 24) ^ s1 ^ (s1 << 16);
    r->s[1] = rotl(s1, 37);
    return result;
}

static void rng_seed(Rng *r, uint64_t seed) {
    uint64_t z = seed + 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    r->s[0] = z ^ (z >> 31);
    z = seed * 2 + 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    r->s[1] = z ^ (z >> 31);
}

static inline double rng_uniform(Rng *r, double lo, double hi) {
    double u = (rng_next(r) >> 11) * (1.0 / 9007199254740992.0);
    return lo + u * (hi - lo);
}

static inline double rng_normal(Rng *r, double mean, double std) {
    double u1 = rng_uniform(r, 1e-12, 1.0);
    double u2 = rng_uniform(r, 0.0, 2.0 * M_PI);
    return mean + std * sqrt(-2.0 * log(u1)) * cos(u2);
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

typedef struct {
    uint8_t type[GZ][GX][GY];
    int16_t hp[GZ][GX][GY];
} Grid;

// Enforce support: removes all blocks with sideways distance > 2. Returns count removed.
static int check_support(Grid *g) {
    uint8_t dist[GZ][GX][GY];
    int removed = 0;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    for (int z = 0; z < GZ; z++) {
        for (int x = 0; x < GX; x++) {
            for (int y = 0; y < GY; y++) {
                if (g->type[z][x][y] == EMPTY) {
                    dist[z][x][y] = 99;
                    continue;
                }
                if (z == 0) {
                    dist[z][x][y] = 0;
                } else if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) {
                    dist[z][x][y] = 0;
                } else if (g->type[z - 1][x][y] != EMPTY) {
                    dist[z][x][y] = dist[z - 1][x][y];
                } else {
                    dist[z][x][y] = 99;
                }
            }
        }
        // Two relaxation steps (0 -> 1, 1 -> 2)
        for (int step = 0; step < 2; step++) {
            for (int x = 0; x < GX; x++) {
                for (int y = 0; y < GY; y++) {
                    if (dist[z][x][y] == step) {
                        for (int d = 0; d < 4; d++) {
                            int nx = x + dx[d], ny = y + dy[d];
                            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                                if (g->type[z][nx][ny] != EMPTY && dist[z][nx][ny] > step + 1) {
                                    dist[z][nx][ny] = step + 1;
                                }
                            }
                        }
                    }
                }
            }
        }
        for (int x = 0; x < GX; x++) {
            for (int y = 0; y < GY; y++) {
                if (g->type[z][x][y] != EMPTY && dist[z][x][y] > 2) {
                    g->type[z][x][y] = EMPTY;
                    g->hp[z][x][y] = 0;
                    removed++;
                }
            }
        }
    }
    return removed;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

typedef struct {
    int x, y, z;
} Cell;

// Trace parabola from (x0, y0, 0.5) through (tx, ty, 1.0) with z(0.5) = h_mid
static int trace_arc(double x0, double y0, double tx, double ty, double h_mid, Cell *out_cells) {
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    // Find t_ground > 0 where z(t) = 0: a*t^2 + b*t + 0.5 = 0
    // Since a < 0 (h_mid in [3,9] => a in [-33, -9]), positive root is (-b - sqrt(b*b - 4*a*c)) / (2*a)
    double disc = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc)) / (2.0 * a);

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    double vx = tx - x0;
    double vy = ty - y0;

    if (fabs(vx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = (k - x0) / vx;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = (k - y0) / vy;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= GZ; k++) {
        double ck = c - k;
        double d = b * b - 4.0 * a * ck;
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
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double px = x0 + tm * vx;
        double py = y0 + tm * vy;
        double pz = (a * tm + b) * tm + c;
        if (px < 0.0 || px >= GX || py < 0.0 || py >= GY || pz < 0.0) {
            if (tm > 0.05) break; // Left grid
            continue;
        }
        if (pz >= GZ) continue; // Above grid (could still descend back in)
        int ix = (int)floor(px);
        int iy = (int)floor(py);
        int iz = (int)floor(pz);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY || iz < 0 || iz >= GZ) continue;
        if (ncells > 0 && out_cells[ncells - 1].x == ix &&
            out_cells[ncells - 1].y == iy && out_cells[ncells - 1].z == iz) {
            continue;
        }
        out_cells[ncells].x = ix;
        out_cells[ncells].y = iy;
        out_cells[ncells].z = iz;
        ncells++;
    }
    return ncells;
}

static int trace_ram(double x0, double y0, double tx, double ty, Cell *out_cells) {
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    double vx = tx - x0;
    double vy = ty - y0;
    if (fabs(vx) > 1e-12) {
        for (int k = 0; k <= GX; k++) {
            double t = (k - x0) / vx;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-12) {
        for (int k = 0; k <= GY; k++) {
            double t = (k - y0) / vy;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    qsort(ts, nt, sizeof(double), cmp_double);

    int ncells = 0;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double px = x0 + tm * vx;
        double py = y0 + tm * vy;
        int ix = (int)floor(px);
        int iy = (int)floor(py);
        if (ix < 0) ix = 0; if (ix >= GX) ix = GX - 1;
        if (iy < 0) iy = 0; if (iy >= GY) iy = GY - 1;
        if (ncells > 0 && out_cells[ncells - 1].x == ix && out_cells[ncells - 1].y == iy) continue;
        out_cells[ncells].x = ix;
        out_cells[ncells].y = iy;
        out_cells[ncells].z = 0;
        ncells++;
    }
    return ncells;
}

static void random_edge_point(Rng *rng, double *x0, double *y0) {
    int edge = (int)(rng_next(rng) & 3ULL);
    double pos = rng_uniform(rng, 0.5, 23.5);
    switch (edge) {
        case 0: *x0 = 0.0;  *y0 = pos;  break;
        case 1: *x0 = 24.0; *y0 = pos;  break;
        case 2: *x0 = pos;  *y0 = 0.0;  break;
        case 3: *x0 = pos;  *y0 = 24.0; break;
    }
}

static void fire_burn(Grid *g, int sx, int sy, int sz) {
    // Neighbour order: up, +x, -x, +y, -y, down
    static const int dz[6] = {1, 0, 0, 0, 0, -1};
    static const int dx[6] = {0, 1, -1, 0, 0, 0};
    static const int dy[6] = {0, 0, 0, 1, -1, 0};

    Cell q[8];
    int head = 0, tail = 0;
    q[tail++] = (Cell){sx, sy, sz};
    g->type[sz][sx][sy] = EMPTY;
    g->hp[sz][sx][sy] = 0;

    while (head < tail) {
        Cell cur = q[head++];
        if (tail >= 8) continue;
        for (int d = 0; d < 6; d++) {
            int nx = cur.x + dx[d];
            int ny = cur.y + dy[d];
            int nz = cur.z + dz[d];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                if (g->type[nz][nx][ny] == WOOD) {
                    g->type[nz][nx][ny] = EMPTY;
                    g->hp[nz][nx][ny] = 0;
                    q[tail++] = (Cell){nx, ny, nz};
                    if (tail >= 8) break;
                }
            }
        }
    }
    check_support(g);
}

typedef struct {
    int death_by_boulder;
    int death_by_ram;
    long long coins_left_sum;
    long long boulder_core_dmg;
    long long ram_core_dmg;
} Stats;

static int run_siege(const BlockSpec *blocks, int nblocks, int init_cost, uint64_t seed, Stats *st) {
    Grid g;
    memset(&g, 0, sizeof(g));
    for (int i = 0; i < nblocks; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
        g.type[z][x][y] = blocks[i].type;
        g.hp[z][x][y] = BLOCK_HP[blocks[i].type];
    }

    int coins = 1000 - init_cost;
    int core_hp = 100;
    Rng rng;
    rng_seed(&rng, seed);

    Cell path[128];
    uint8_t shot_types[64]; // 0 = boulder, 1 = fire

    for (int wave = 1; wave <= 40; wave++) {
        int nb = 4 + wave;
        int nf = (wave % 2 == 0) ? wave : 0;
        int nshots = nb + nf;
        for (int i = 0; i < nb; i++) shot_types[i] = 0;
        for (int i = 0; i < nf; i++) shot_types[nb + i] = 1;
        // Fisher-Yates shuffle
        for (int i = nshots - 1; i > 0; i--) {
            int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
            uint8_t tmp = shot_types[i];
            shot_types[i] = shot_types[j];
            shot_types[j] = tmp;
        }

        int b_dmg_base = 60 + 6 * wave;
        for (int s = 0; s < nshots; s++) {
            double x0, y0;
            random_edge_point(&rng, &x0, &y0);
            if (shot_types[s] == 0) {
                double tx = rng_normal(&rng, 12.0, 1.6);
                double ty = rng_normal(&rng, 12.0, 1.6);
                double hm = rng_uniform(&rng, 3.0, 9.0);
                int nc = trace_arc(x0, y0, tx, ty, hm, path);
                int dmg = b_dmg_base;
                for (int c = 0; c < nc && dmg > 0; c++) {
                    int ix = path[c].x, iy = path[c].y, iz = path[c].z;
                    if (is_core(ix, iy, iz)) {
                        core_hp -= dmg;
                        if (st) st->boulder_core_dmg += dmg;
                        dmg = 0;
                        if (core_hp <= 0) {
                            if (st) { st->death_by_boulder++; st->coins_left_sum += coins; }
                            return wave - 1;
                        }
                        break;
                    }
                    if (g.type[iz][ix][iy] != EMPTY) {
                        if (g.hp[iz][ix][iy] > dmg) {
                            g.hp[iz][ix][iy] -= dmg;
                            dmg = 0;
                            break;
                        } else {
                            dmg -= g.hp[iz][ix][iy];
                            g.type[iz][ix][iy] = EMPTY;
                            g.hp[iz][ix][iy] = 0;
                            check_support(&g);
                        }
                    }
                }
            } else {
                double tx = rng_normal(&rng, 12.0, 2.4);
                double ty = rng_normal(&rng, 12.0, 2.4);
                double hm = rng_uniform(&rng, 3.0, 9.0);
                int nc = trace_arc(x0, y0, tx, ty, hm, path);
                for (int c = 0; c < nc; c++) {
                    int ix = path[c].x, iy = path[c].y, iz = path[c].z;
                    if (is_core(ix, iy, iz)) {
                        break; // hits core, does nothing
                    }
                    if (g.type[iz][ix][iy] != EMPTY) {
                        if (g.type[iz][ix][iy] == WOOD) {
                            fire_burn(&g, ix, iy, iz);
                        }
                        break;
                    }
                }
            }
        }

        if (wave % 3 == 0) {
            int r_dmg_base = 200 + 20 * wave;
            for (int r = 0; r < 2; r++) {
                double x0, y0;
                random_edge_point(&rng, &x0, &y0);
                double tx = rng_uniform(&rng, 11.1, 12.9);
                double ty = rng_uniform(&rng, 11.1, 12.9);
                int nc = trace_ram(x0, y0, tx, ty, path);
                int dmg = r_dmg_base;
                for (int c = 0; c < nc && dmg > 0; c++) {
                    int ix = path[c].x, iy = path[c].y;
                    if (is_core(ix, iy, 0)) {
                        core_hp -= dmg;
                        if (st) st->ram_core_dmg += dmg;
                        dmg = 0;
                        if (core_hp <= 0) {
                            if (st) { st->death_by_ram++; st->coins_left_sum += coins; }
                            return wave - 1;
                        }
                        break;
                    }
                    if (g.type[0][ix][iy] != EMPTY) {
                        if (g.hp[0][ix][iy] > dmg) {
                            g.hp[0][ix][iy] -= dmg;
                            dmg = 0;
                            break;
                        } else {
                            dmg -= g.hp[0][ix][iy];
                            g.type[0][ix][iy] = EMPTY;
                            g.hp[0][ix][iy] = 0;
                            check_support(&g);
                        }
                    }
                }
            }
        }

        // Repair after wave
        for (int i = 0; i < nblocks; i++) {
            int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
            if (g.type[z][x][y] == EMPTY) {
                int cost = BLOCK_COST[blocks[i].type];
                if (coins >= cost) {
                    int supported_below = 0;
                    if (z == 0) supported_below = 1;
                    else if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) supported_below = 1;
                    else if (g.type[z - 1][x][y] != EMPTY) supported_below = 1;

                    if (supported_below) {
                        coins -= cost;
                        g.type[z][x][y] = blocks[i].type;
                        g.hp[z][x][y] = BLOCK_HP[blocks[i].type];
                    }
                }
            }
        }
    }
    if (st) st->coins_left_sum += coins;
    return 40;
}

// Minimal parser for fort.json or compact text format
// Let's parse fort.json directly!
static int parse_fort_json(const char *filename, BlockSpec *blocks, int *init_cost) {
    FILE *f = fopen(filename, "rb");
    if (!f) { perror("fopen"); return -1; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(len + 1);
    fread(buf, 1, len, f);
    buf[len] = 0;
    fclose(f);

    int n = 0;
    const char *p = strstr(buf, "\"blocks\"");
    if (!p) { free(buf); return -1; }
    p = strchr(p, '[');
    if (!p) { free(buf); return -1; }

    while ((p = strchr(p, '{')) != NULL) {
        const char *end = strchr(p, '}');
        if (!end) break;
        int x = -1, y = -1, z = -1;
        BlockType bt = EMPTY;

        const char *px = strstr(p, "\"x\"");
        if (px && px < end) { px = strchr(px, ':'); if (px) x = atoi(px + 1); }
        const char *py = strstr(p, "\"y\"");
        if (py && py < end) { py = strchr(py, ':'); if (py) y = atoi(py + 1); }
        const char *pz = strstr(p, "\"z\"");
        if (pz && pz < end) { pz = strchr(pz, ':'); if (pz) z = atoi(pz + 1); }
        const char *pt = strstr(p, "\"type\"");
        if (pt && pt < end) {
            pt = strchr(pt, ':');
            if (pt && pt < end) {
                pt++;
                while (pt < end && (*pt == ' ' || *pt == '\t' || *pt == '\n' || *pt == '"')) pt++;
                if (strncmp(pt, "wood", 4) == 0) bt = WOOD;
                else if (strncmp(pt, "stone", 5) == 0) bt = STONE;
                else if (strncmp(pt, "iron", 4) == 0) bt = IRON;
            }
        }
        if (n >= MAX_BLOCKS) { fprintf(stderr, "Too many blocks\n"); free(buf); return -1; }
        blocks[n++] = (BlockSpec){x, y, z, bt};
        p = end + 1;
    }
    free(buf);

    // Validate
    Grid g;
    memset(&g, 0, sizeof(g));
    int cost = 0;
    for (int i = 0; i < n; i++) {
        int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z;
        BlockType bt = blocks[i].type;
        if (bt == EMPTY) { fprintf(stderr, "Invalid block type at %d\n", i); return -1; }
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) {
            fprintf(stderr, "Out of bounds (%d,%d,%d)\n", x, y, z); return -1;
        }
        if (is_core(x, y, z)) {
            fprintf(stderr, "Inside core (%d,%d,%d)\n", x, y, z); return -1;
        }
        if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) {
            fprintf(stderr, "Forbidden ground around core (%d,%d,0)\n", x, y); return -1;
        }
        if (g.type[z][x][y] != EMPTY) {
            fprintf(stderr, "Duplicate cell (%d,%d,%d)\n", x, y, z); return -1;
        }
        g.type[z][x][y] = bt;
        g.hp[z][x][y] = BLOCK_HP[bt];
        cost += BLOCK_COST[bt];
    }
    if (cost > 1000) {
        fprintf(stderr, "Over budget: %d > 1000\n", cost); return -1;
    }
    int rem = check_support(&g);
    if (rem > 0) {
        fprintf(stderr, "Invalid support: %d blocks unsupported\n", rem); return -1;
    }
    *init_cost = cost;
    return n;
}

int main(int argc, char **argv) {
    const char *fname = (argc > 1) ? argv[1] : "fort.json";
    int nsieges = (argc > 2) ? atoi(argv[2]) : 1000;
    uint64_t base_seed = (argc > 3) ? strtoull(argv[3], NULL, 10) : 12345ULL;

    BlockSpec blocks[MAX_BLOCKS];
    int init_cost = 0;
    int nblocks = parse_fort_json(fname, blocks, &init_cost);
    if (nblocks < 0) return 1;

    double sum = 0.0, sum2 = 0.0;
    Stats st = {0};
    for (int i = 0; i < nsieges; i++) {
        int sc = run_siege(blocks, nblocks, init_cost, base_seed + (uint64_t)i * 7919ULL, &st);
        sum += sc;
        sum2 += (double)sc * sc;
    }
    double mean = sum / nsieges;
    double var = (sum2 / nsieges) - mean * mean;
    double se = sqrt(var > 0 ? var / nsieges : 0.0);
    printf("VALID blocks=%d cost=%d reserve=%d | mean=%.4f +- %.4f | b_deaths=%d r_deaths=%d avg_coins_left=%.1f b_cdmg=%.1f r_cdmg=%.1f\n",
           nblocks, init_cost, 1000 - init_cost, mean, se,
           st.death_by_boulder, st.death_by_ram,
           (double)st.coins_left_sum / nsieges,
           (double)st.boulder_core_dmg / nsieges,
           (double)st.ram_core_dmg / nsieges);
    return 0;
}
