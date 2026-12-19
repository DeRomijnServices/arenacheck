#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define GRID_X 24
#define GRID_Y 24
#define GRID_Z 10
#define MAX_BLOCKS 1024

// Block types: 0=empty, 1=wood, 2=stone, 3=iron
static const int COST[4] = {0, 1, 3, 14};
static const int HP[4]   = {0, 30, 80, 240};

typedef struct {
    int x, y, z, type;
} Block;

typedef struct {
    int n_blocks;
    Block blocks[MAX_BLOCKS];
    int total_cost;
} Fort;

// Fast RNG: xoshiro256**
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

static inline void rng_seed(RNG *r, uint64_t seed) {
    for (int i = 0; i < 4; i++) {
        seed += 0x9e3779b97f4a7c15ULL;
        uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        r->s[i] = z ^ (z >> 31);
    }
}

static inline double rng_uniform(RNG *r) {
    return (rng_next(r) >> 11) * (1.0 / 9007199254740992.0);
}

static inline double rng_normal(RNG *r) {
    double u1 = rng_uniform(r);
    double u2 = rng_uniform(r);
    if (u1 < 1e-12) u1 = 1e-12;
    return sqrt(-2.0 * log(u1)) * cos(6.2831853071795864769 * u2);
}

static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

// Grid state during a siege
typedef struct {
    int hp[GRID_X][GRID_Y][GRID_Z];
    int type[GRID_X][GRID_Y][GRID_Z];
    int core_hp;
    int coins;
    int death_by_ram;
    int death_wave;
    int blocks_collapsed;
    int blocks_burned;
    int repairs_done;
} SimState;

// Recompute support layer by layer; remove unsupported blocks
static void check_support(SimState *st) {
    unsigned char cost[GRID_Z][GRID_X][GRID_Y];
    for (int z = 0; z < GRID_Z; z++) {
        for (int x = 0; x < GRID_X; x++) {
            for (int y = 0; y < GRID_Y; y++) {
                if (st->type[x][y][z] == 0) {
                    cost[z][x][y] = 99;
                } else if (z == 0 || (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12))) {
                    cost[z][x][y] = 0;
                } else {
                    cost[z][x][y] = cost[z - 1][x][y];
                }
            }
        }
        // Pass 1: 0 -> 1
        for (int x = 0; x < GRID_X; x++) {
            for (int y = 0; y < GRID_Y; y++) {
                if (st->type[x][y][z] && cost[z][x][y] > 1) {
                    if ((x > 0 && cost[z][x-1][y] == 0) ||
                        (x < GRID_X-1 && cost[z][x+1][y] == 0) ||
                        (y > 0 && cost[z][x][y-1] == 0) ||
                        (y < GRID_Y-1 && cost[z][x][y+1] == 0)) {
                        cost[z][x][y] = 1;
                    }
                }
            }
        }
        // Pass 2: 1 -> 2
        for (int x = 0; x < GRID_X; x++) {
            for (int y = 0; y < GRID_Y; y++) {
                if (st->type[x][y][z] && cost[z][x][y] > 2) {
                    if ((x > 0 && cost[z][x-1][y] <= 1) ||
                        (x < GRID_X-1 && cost[z][x+1][y] <= 1) ||
                        (y > 0 && cost[z][x][y-1] <= 1) ||
                        (y < GRID_Y-1 && cost[z][x][y+1] <= 1)) {
                        cost[z][x][y] = 2;
                    }
                }
            }
        }
        // Remove unsupported
        for (int x = 0; x < GRID_X; x++) {
            for (int y = 0; y < GRID_Y; y++) {
                if (st->type[x][y][z] && cost[z][x][y] > 2) {
                    st->type[x][y][z] = 0;
                    st->hp[x][y][z] = 0;
                    cost[z][x][y] = 99;
                    st->blocks_collapsed++;
                }
            }
        }
    }
}

// Validate fort support and rules
int validate_fort(const Fort *f) {
    if (f->total_cost > 1000) return 0;
    SimState st;
    memset(&st, 0, sizeof(st));
    for (int i = 0; i < f->n_blocks; i++) {
        Block b = f->blocks[i];
        if (b.x < 0 || b.x >= GRID_X || b.y < 0 || b.y >= GRID_Y || b.z < 0 || b.z >= GRID_Z) return 0;
        if (is_core(b.x, b.y, b.z)) return 0;
        if (b.type < 1 || b.type > 3) return 0;
        if (st.type[b.x][b.y][b.z] != 0) return 0;
        st.type[b.x][b.y][b.z] = b.type;
        st.hp[b.x][b.y][b.z] = HP[b.type];
    }
    check_support(&st);
    return st.blocks_collapsed == 0;
}

static void insert_sort(double *arr, int n) {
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

static void draw_edge_point(RNG *rng, double *sx, double *sy) {
    int edge = (int)(rng_next(rng) & 3);
    double pos = 0.5 + rng_uniform(rng) * 23.0;
    if (edge == 0) { *sx = 0.0; *sy = pos; }
    else if (edge == 1) { *sx = 24.0; *sy = pos; }
    else if (edge == 2) { *sx = pos; *sy = 0.0; }
    else { *sx = pos; *sy = 24.0; }
}

static void fire_bfs(SimState *st, int sx, int sy, int sz) {
    // BFS up to 8 wood blocks; order: up, +x, -x, +y, -y, down
    int qx[16], qy[16], qz[16];
    int head = 0, tail = 0;
    qx[tail] = sx; qy[tail] = sy; qz[tail] = sz; tail++;
    st->type[sx][sy][sz] = 0;
    st->hp[sx][sy][sz] = 0;
    st->blocks_burned++;
    int count = 1;
    const int dx[6] = {0, 1, -1, 0, 0, 0};
    const int dy[6] = {0, 0, 0, 1, -1, 0};
    const int dz[6] = {1, 0, 0, 0, 0, -1};
    while (head < tail && count < 8) {
        int x = qx[head], y = qy[head], z = qz[head];
        head++;
        for (int d = 0; d < 6 && count < 8; d++) {
            int nx = x + dx[d], ny = y + dy[d], nz = z + dz[d];
            if (nx >= 0 && nx < GRID_X && ny >= 0 && ny < GRID_Y && nz >= 0 && nz < GRID_Z) {
                if (st->type[nx][ny][nz] == 1) {
                    st->type[nx][ny][nz] = 0;
                    st->hp[nx][ny][nz] = 0;
                    st->blocks_burned++;
                    qx[tail] = nx; qy[tail] = ny; qz[tail] = nz; tail++;
                    count++;
                }
            }
        }
    }
    check_support(st);
}

static void sim_arc_shot(SimState *st, RNG *rng, int is_fire, int dmg) {
    double sx, sy;
    draw_edge_point(rng, &sx, &sy);
    double sigma = is_fire ? 2.4 : 1.6;
    double tx = 12.0 + rng_normal(rng) * sigma;
    double ty = 12.0 + rng_normal(rng) * sigma;
    double h_mid = 3.0 + rng_uniform(rng) * 6.0;

    double vx = tx - sx;
    double vy = ty - sy;
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    double disc = b * b - 4.0 * a * c;
    double t_end = (-b - sqrt(disc)) / (2.0 * a); // a < 0, so -sqrt gives positive root > 1

    double ts[96];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    if (fabs(vx) > 1e-9) {
        for (int k = 0; k <= GRID_X; k++) {
            double t = (k - sx) / vx;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-9) {
        for (int k = 0; k <= GRID_Y; k++) {
            double t = (k - sy) / vy;
            if (t > 0.0 && t < t_end) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= GRID_Z; k++) {
        double dk = b * b - 4.0 * a * (c - k);
        if (dk > 0.0) {
            double sq = sqrt(dk);
            double t1 = (-b + sq) / (2.0 * a);
            double t2 = (-b - sq) / (2.0 * a);
            if (t1 > 0.0 && t1 < t_end) ts[nt++] = t1;
            if (t2 > 0.0 && t2 < t_end) ts[nt++] = t2;
        }
    }
    insert_sort(ts, nt);

    int prev_x = -1, prev_y = -1, prev_z = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double px = sx + vx * tm;
        double py = sy + vy * tm;
        double pz = (a * tm + b) * tm + c;
        if (px < 0.0 || px >= 24.0 || py < 0.0 || py >= 24.0 || pz < 0.0) {
            if (tm > 0.05) break; // exited grid
            continue;
        }
        if (pz >= 10.0) continue;
        int ix = (int)floor(px);
        int iy = (int)floor(py);
        int iz = (int)floor(pz);
        if (ix == prev_x && iy == prev_y && iz == prev_z) continue;
        prev_x = ix; prev_y = iy; prev_z = iz;

        if (is_core(ix, iy, iz)) {
            if (!is_fire) {
                st->core_hp -= dmg;
                return;
            } else {
                // Fire pot does nothing to core; stop? Or pass?
                return;
            }
        }
        int tp = st->type[ix][iy][iz];
        if (tp != 0) {
            if (is_fire) {
                if (tp == 1) {
                    fire_bfs(st, ix, iy, iz);
                }
                return;
            } else {
                if (dmg < st->hp[ix][iy][iz]) {
                    st->hp[ix][iy][iz] -= dmg;
                    return;
                } else {
                    dmg -= st->hp[ix][iy][iz];
                    st->hp[ix][iy][iz] = 0;
                    st->type[ix][iy][iz] = 0;
                    check_support(st);
                    if (dmg <= 0) return;
                }
            }
        }
    }
}

static void sim_ram(SimState *st, RNG *rng, int dmg) {
    double sx, sy;
    draw_edge_point(rng, &sx, &sy);
    double tx = 11.1 + rng_uniform(rng) * 1.8;
    double ty = 11.1 + rng_uniform(rng) * 1.8;
    double vx = tx - sx;
    double vy = ty - sy;

    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;

    if (fabs(vx) > 1e-9) {
        for (int k = 0; k <= GRID_X; k++) {
            double t = (k - sx) / vx;
            if (t > 0.0 && t < 1.0) ts[nt++] = t;
        }
    }
    if (fabs(vy) > 1e-9) {
        for (int k = 0; k <= GRID_Y; k++) {
            double t = (k - sy) / vy;
            if (t > 0.0 && t < 1.0) ts[nt++] = t;
        }
    }
    insert_sort(ts, nt);

    int prev_x = -1, prev_y = -1;
    for (int i = 0; i < nt - 1; i++) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)floor(sx + vx * tm);
        int iy = (int)floor(sy + vy * tm);
        if (ix < 0 || ix >= GRID_X || iy < 0 || iy >= GRID_Y) continue;
        if (ix == prev_x && iy == prev_y) continue;
        prev_x = ix; prev_y = iy;

        if (is_core(ix, iy, 0)) {
            st->core_hp -= dmg;
            return;
        }
        int tp = st->type[ix][iy][0];
        if (tp != 0) {
            if (dmg < st->hp[ix][iy][0]) {
                st->hp[ix][iy][0] -= dmg;
                return;
            } else {
                dmg -= st->hp[ix][iy][0];
                st->hp[ix][iy][0] = 0;
                st->type[ix][iy][0] = 0;
                check_support(st);
                if (dmg <= 0) return;
            }
        }
    }
}

int run_one_siege(const Fort *f, uint64_t seed, SimState *out_st) {
    SimState st;
    memset(&st, 0, sizeof(st));
    for (int i = 0; i < f->n_blocks; i++) {
        Block b = f->blocks[i];
        st.type[b.x][b.y][b.z] = b.type;
        st.hp[b.x][b.y][b.z] = HP[b.type];
    }
    st.core_hp = 100;
    st.coins = 1000 - f->total_cost;
    st.death_by_ram = 0;
    st.death_wave = 41;

    RNG rng;
    rng_seed(&rng, seed);

    int survived = 0;
    int shot_types[128];

    for (int w = 1; w <= 40; w++) {
        int n_boulders = 4 + w;
        int n_fire = (w % 2 == 0) ? w : 0;
        int total = n_boulders + n_fire;
        for (int i = 0; i < n_boulders; i++) shot_types[i] = 0;
        for (int i = 0; i < n_fire; i++) shot_types[n_boulders + i] = 1;
        // Fisher-Yates shuffle
        for (int i = total - 1; i > 0; i--) {
            int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
            int tmp = shot_types[i]; shot_types[i] = shot_types[j]; shot_types[j] = tmp;
        }

        int b_dmg = 60 + 6 * w;
        for (int i = 0; i < total; i++) {
            sim_arc_shot(&st, &rng, shot_types[i], b_dmg);
            if (st.core_hp <= 0) {
                st.death_by_ram = 0;
                st.death_wave = w;
                if (out_st) *out_st = st;
                return survived;
            }
        }

        if (w % 3 == 0) {
            int r_dmg = 200 + 20 * w;
            for (int r = 0; r < 2; r++) {
                sim_ram(&st, &rng, r_dmg);
                if (st.core_hp <= 0) {
                    st.death_by_ram = 1;
                    st.death_wave = w;
                    if (out_st) *out_st = st;
                    return survived;
                }
            }
        }

        survived = w;

        // Repairs
        for (int i = 0; i < f->n_blocks; i++) {
            Block b = f->blocks[i];
            if (st.type[b.x][b.y][b.z] == 0) {
                int c = COST[b.type];
                if (st.coins >= c) {
                    int ok = (b.z == 0) ||
                             (b.z == 2 && (b.x == 11 || b.x == 12) && (b.y == 11 || b.y == 12)) ||
                             (b.z > 0 && st.type[b.x][b.y][b.z - 1] != 0);
                    if (ok) {
                        st.type[b.x][b.y][b.z] = b.type;
                        st.hp[b.x][b.y][b.z] = HP[b.type];
                        st.coins -= c;
                        st.repairs_done++;
                    }
                }
            }
        }
    }
    if (out_st) *out_st = st;
    return survived;
}

// Exported C API for ctypes
double eval_fort_raw(int n_blocks, const int *xs, const int *ys, const int *zs, const int *types,
                     int n_sieges, uint64_t base_seed,
                     double *out_se, double *out_ram_death_frac, double *out_avg_coins,
                     double *out_avg_collapsed, double *out_avg_burned) {
    Fort f;
    f.n_blocks = n_blocks;
    f.total_cost = 0;
    for (int i = 0; i < n_blocks; i++) {
        f.blocks[i].x = xs[i];
        f.blocks[i].y = ys[i];
        f.blocks[i].z = zs[i];
        f.blocks[i].type = types[i];
        f.total_cost += COST[types[i]];
    }
    if (!validate_fort(&f)) return -1.0;

    double sum = 0.0, sum2 = 0.0;
    int ram_deaths = 0, deaths = 0;
    double sum_coins = 0.0, sum_col = 0.0, sum_burn = 0.0;

    for (int s = 0; s < n_sieges; s++) {
        SimState st;
        int sc = run_one_siege(&f, base_seed + (uint64_t)s * 1000003ULL, &st);
        sum += sc;
        sum2 += (double)sc * sc;
        if (sc < 40) {
            deaths++;
            if (st.death_by_ram) ram_deaths++;
        }
        sum_coins += st.coins;
        sum_col += st.blocks_collapsed;
        sum_burn += st.blocks_burned;
    }
    double mean = sum / n_sieges;
    double var = (sum2 / n_sieges) - mean * mean;
    if (var < 0.0) var = 0.0;
    if (out_se) *out_se = sqrt(var / n_sieges);
    if (out_ram_death_frac) *out_ram_death_frac = deaths > 0 ? (double)ram_deaths / deaths : 0.0;
    if (out_avg_coins) *out_avg_coins = sum_coins / n_sieges;
    if (out_avg_collapsed) *out_avg_collapsed = sum_col / n_sieges;
    if (out_avg_burned) *out_avg_burned = sum_burn / n_sieges;
    return mean;
}
