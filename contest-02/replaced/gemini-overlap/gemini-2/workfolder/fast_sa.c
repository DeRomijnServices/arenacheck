#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

#include "sim.c"

typedef struct {
    int ox, oy;
    double dist;
} XYOrbit;

static XYOrbit xy_orbits[78];
static int xy_to_orb[12][12];

static void init_orbits(void) {
    int k = 0;
    for (int ox = 0; ox < 12; ox++) {
        for (int oy = ox; oy < 12; oy++) {
            xy_orbits[k].ox = ox;
            xy_orbits[k].oy = oy;
            xy_orbits[k].dist = hypot(ox - 11.5, oy - 11.5);
            k++;
        }
    }
    for (int i = 0; i < 78; i++) {
        for (int j = i + 1; j < 78; j++) {
            if (xy_orbits[j].dist < xy_orbits[i].dist) {
                XYOrbit tmp = xy_orbits[i];
                xy_orbits[i] = xy_orbits[j];
                xy_orbits[j] = tmp;
            }
        }
    }
    for (int i = 0; i < 78; i++) {
        xy_to_orb[xy_orbits[i].ox][xy_orbits[i].oy] = i;
    }
}

static inline int get_xy_orb(int x, int y) {
    int rx = (x < 12) ? x : (23 - x);
    int ry = (y < 12) ? y : (23 - y);
    if (rx > ry) { int t = rx; rx = ry; ry = t; }
    return xy_to_orb[rx][ry];
}

typedef struct {
    int x, y;
    double dist;
} ColOrder;

static ColOrder col_order[576];

static void init_col_order(void) {
    int k = 0;
    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 24; x++) {
            col_order[k].x = x;
            col_order[k].y = y;
            col_order[k].dist = hypot(x - 11.5, y - 11.5);
            k++;
        }
    }
    for (int i = 0; i < 576; i++) {
        for (int j = i + 1; j < 576; j++) {
            if (col_order[j].dist < col_order[i].dist) {
                ColOrder tmp = col_order[i];
                col_order[i] = col_order[j];
                col_order[j] = tmp;
            }
        }
    }
}

static int build_blocks_from_state(const uint8_t state[78][10], BlockSpec *out_blocks) {
    int n = 0;
    for (int c = 0; c < 576; c++) {
        int x = col_order[c].x;
        int y = col_order[c].y;
        int orb = get_xy_orb(x, y);
        for (int z = 0; z < 10; z++) {
            if (is_core(x, y, z)) continue;
            if (z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14) continue;
            uint8_t st = state[orb][z];
            if (st == 0) continue;
            int bt = 0;
            if (st <= 3) bt = st;
            else if (st == 4) bt = ((x + y + z) & 1) ? 2 : 1;
            else if (st == 5) bt = ((x + y + z) & 1) ? 0 : 1;
            if (bt > 0) {
                out_blocks[n].x = x;
                out_blocks[n].y = y;
                out_blocks[n].z = z;
                out_blocks[n].type = bt;
                n++;
            }
        }
    }
    return n;
}

static void save_json(const char *path, int n_blocks, const BlockSpec *blocks) {
    static const char *TNAMES[4] = {"", "wood", "stone", "iron"};
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "{\"blocks\":[");
    for (int i = 0; i < n_blocks; i++) {
        if (i > 0) fputc(',', f);
        fprintf(f, "{\"x\":%d,\"y\":%d,\"z\":%d,\"type\":\"%s\"}",
                blocks[i].x, blocks[i].y, blocks[i].z, TNAMES[blocks[i].type]);
    }
    fprintf(f, "]}");
    fclose(f);
}

// Create lean high-repair seed design parameterized by thread id!
static void make_seed_state(int tid, uint8_t st[78][10]) {
    memset(st, 0, sizeof(uint8_t) * 78 * 10);
    double r_stone = 4.5 + 0.5 * (tid % 5);   // 4.5 .. 6.5
    double r_wood  = 8.5 + 1.0 * (tid % 4);   // 8.5 .. 11.5
    int z1_iron    = (tid % 2 == 1);
    int use_ring4  = (tid >= 5);

    for (int o = 0; o < 78; o++) {
        int ox = xy_orbits[o].ox;
        int oy = xy_orbits[o].oy;
        double d = xy_orbits[o].dist;
        int cheb = (11 - ox > 11 - oy) ? (11 - ox) : (11 - oy);

        // z = 0 ram shield outside 9..14
        if (cheb >= 3) {
            if (d <= r_stone) st[o][0] = 2; // stone
            else if (d <= r_wood) st[o][0] = (tid % 3 == 0) ? 4 : 1; // checker wood/stone or wood
        }

        if (!use_ring4) {
            // Ultra-lean tight citadel right around core!
            // Buttresses at (8, 10..11) -> ox=8, oy in 10..11
            if (ox == 8 && oy >= 10) {
                st[o][0] = 2;
                st[o][1] = 2;
                st[o][2] = 2;
            }
            if (ox == 9 && oy >= 10) {
                st[o][1] = 2;
                st[o][2] = 2;
                st[o][3] = 2;
            }
            if (cheb == 1) { // 10..13 collar around core!
                st[o][1] = z1_iron ? 3 : 2;
                st[o][2] = 2;
                st[o][3] = 2;
                st[o][4] = 2;
            }
            if (cheb == 0) { // 11..12 top of core!
                st[o][2] = 2;
                st[o][3] = 2;
                st[o][4] = 2;
                st[o][5] = 2;
            }
        } else {
            // Grounded Ring 4 wall + Core umbrella (100% repairable!)
            if (cheb == 3 && d <= 4.6) {
                st[o][0] = 2;
                for (int z = 1; z <= 5; z++) st[o][z] = (tid % 2 == 0) ? 2 : 4;
            }
            if (cheb == 0) {
                for (int z = 2; z <= 5; z++) st[o][z] = 2;
            }
            if (cheb == 1) {
                st[o][2] = 2;
                st[o][3] = 2;
            }
        }
    }
}

static pthread_mutex_t best_mtx = PTHREAD_MUTEX_INITIALIZER;
static double g_best_val = -1.0;
static int g_best_cost = 9999;
static uint8_t g_best_state[78][10];
static Siege *g_val_pool = NULL;
#define N_VAL 1000

typedef struct {
    int tid;
    Siege *train_pool;
    int n_train;
} ThreadCtx;

static void *sa_worker(void *arg) {
    ThreadCtx *ctx = (ThreadCtx *)arg;
    int tid = ctx->tid;
    RNG rng;
    rng_seed(&rng, 10007ULL + (uint64_t)tid * 99991ULL);

    uint8_t cur[78][10], local_best[78][10];
    make_seed_state(tid, cur);

    BlockSpec blocks[5760];
    int nb = build_blocks_from_state(cur, blocks);
    double cur_sc = evaluate_fort(nb, blocks, ctx->train_pool, ctx->n_train, NULL);
    if (cur_sc < 0) {
        // fallback minimal valid core tower
        memset(cur, 0, sizeof(cur));
        cur[0][2] = 2;
        nb = build_blocks_from_state(cur, blocks);
        cur_sc = evaluate_fort(nb, blocks, ctx->train_pool, ctx->n_train, NULL);
    }
    memcpy(local_best, cur, sizeof(cur));
    double local_best_sc = cur_sc;

    // Check initial seed on global validation
    {
        double vsc = evaluate_fort(nb, blocks, g_val_pool, N_VAL, NULL);
        int cost = 0; validate_fort(nb, blocks, &cost);
        pthread_mutex_lock(&best_mtx);
        if (vsc > g_best_val) {
            g_best_val = vsc;
            g_best_cost = cost;
            memcpy(g_best_state, cur, sizeof(cur));
            save_json("best_fort.json", nb, blocks);
            printf("[T%d SEED] train=%.3f | VAL_1000=%.3f | cost=%d (rep=%d) n=%d\n",
                   tid, cur_sc, vsc, cost, 1000 - cost, nb);
            fflush(stdout);
        }
        pthread_mutex_unlock(&best_mtx);
    }

    int ITERS = 3500;
    for (int it = 0; it < ITERS; it++) {
        double temp = 0.35 * pow(0.008, (double)it / (double)ITERS);
        uint8_t nxt[78][10];
        memcpy(nxt, cur, sizeof(cur));

        int rmode = rng_int(&rng, 10);
        if (rmode < 2) {
            // Column mutation
            int o = rng_int(&rng, 78);
            int h = rng_int(&rng, 8);
            int mat = rng_int(&rng, 5);
            int z0 = (xy_orbits[o].ox >= 9 && xy_orbits[o].oy >= 9) ? ((xy_orbits[o].ox == 11 && xy_orbits[o].oy == 11) ? 2 : 1) : 0;
            for (int z = z0; z < 9; z++) nxt[o][z] = (z < z0 + h) ? (uint8_t)mat : 0;
        } else if (rmode < 4) {
            // Swap/tweak two orbits (e.g. trade outer block for repair budget or inner block!)
            for (int k = 0; k < 2; k++) {
                int o = rng_int(&rng, 78);
                int z = rng_int(&rng, 8);
                int ms = (z == 0) ? 6 : 5;
                nxt[o][z] = (uint8_t)rng_int(&rng, ms);
            }
        } else if (rmode == 4) {
            // Global z=0 outer trim or expand
            int o = 10 + rng_int(&rng, 68);
            nxt[o][0] = (uint8_t)rng_int(&rng, 6);
        } else {
            // Single (orbit, z) tweak biased toward inner orbits
            int o = (rng_int(&rng, 3) > 0) ? rng_int(&rng, 36) : rng_int(&rng, 78);
            int z = rng_int(&rng, 8);
            int ms = (z == 0) ? 6 : 5;
            nxt[o][z] = (uint8_t)rng_int(&rng, ms);
        }

        nb = build_blocks_from_state(nxt, blocks);
        double sc = evaluate_fort(nb, blocks, ctx->train_pool, ctx->n_train, NULL);
        if (sc < 0) continue;

        if (sc >= cur_sc || rng_uniform01(&rng) < exp((sc - cur_sc) / temp)) {
            cur_sc = sc;
            memcpy(cur, nxt, sizeof(cur));
            if (sc > local_best_sc + 0.02) {
                local_best_sc = sc;
                memcpy(local_best, nxt, sizeof(nxt));
                double vsc = evaluate_fort(nb, blocks, g_val_pool, N_VAL, NULL);
                int cost = 0; validate_fort(nb, blocks, &cost);
                pthread_mutex_lock(&best_mtx);
                if (vsc > g_best_val) {
                    g_best_val = vsc;
                    g_best_cost = cost;
                    memcpy(g_best_state, nxt, sizeof(nxt));
                    save_json("best_fort.json", nb, blocks);
                    printf("[T%d it=%d] train=%.3f | VAL_1000=%.3f | cost=%d (rep=%d) n=%d\n",
                           tid, it, sc, vsc, cost, 1000 - cost, nb);
                    fflush(stdout);
                }
                pthread_mutex_unlock(&best_mtx);
            }
        }
    }

    // Coordinate ascent polish on this thread's best!
    memcpy(cur, local_best, sizeof(cur));
    nb = build_blocks_from_state(cur, blocks);
    cur_sc = evaluate_fort(nb, blocks, ctx->train_pool, ctx->n_train, NULL);
    int cur_cost = 0; validate_fort(nb, blocks, &cur_cost);

    for (int o = 0; o < 78; o++) {
        for (int z = 0; z < 8; z++) {
            uint8_t orig = cur[o][z];
            uint8_t win = orig;
            int ms = (z == 0) ? 6 : 5;
            for (int s = 0; s < ms; s++) {
                if (s == orig) continue;
                cur[o][z] = (uint8_t)s;
                nb = build_blocks_from_state(cur, blocks);
                int cost = 0;
                if (validate_fort(nb, blocks, &cost) != 0) continue;
                double sc = evaluate_fort(nb, blocks, ctx->train_pool, ctx->n_train, NULL);
                if (sc > cur_sc + 1e-9 || (fabs(sc - cur_sc) <= 1e-9 && cost < cur_cost)) {
                    cur_sc = sc;
                    cur_cost = cost;
                    win = (uint8_t)s;
                }
            }
            cur[o][z] = win;
        }
    }
    nb = build_blocks_from_state(cur, blocks);
    double vsc = evaluate_fort(nb, blocks, g_val_pool, N_VAL, NULL);
    pthread_mutex_lock(&best_mtx);
    if (vsc > g_best_val || (fabs(vsc - g_best_val) <= 1e-9 && cur_cost < g_best_cost)) {
        g_best_val = vsc;
        g_best_cost = cur_cost;
        memcpy(g_best_state, cur, sizeof(cur));
        save_json("best_fort.json", nb, blocks);
        printf("[T%d POLISH] train=%.3f | VAL_1000=%.3f | cost=%d (rep=%d) n=%d\n",
               tid, cur_sc, vsc, cur_cost, 1000 - cur_cost, nb);
        fflush(stdout);
    }
    pthread_mutex_unlock(&best_mtx);
    return NULL;
}

int main(void) {
    init_orbits();
    init_col_order();
    g_val_pool = create_siege_pool(N_VAL, 20260401ULL);

    pthread_t tids[10];
    ThreadCtx ctx[10];
    for (int t = 0; t < 10; t++) {
        ctx[t].tid = t;
        ctx[t].n_train = 120;
        ctx[t].train_pool = create_siege_pool(120, 50000ULL + (uint64_t)t * 7777ULL);
        pthread_create(&tids[t], NULL, sa_worker, &ctx[t]);
    }
    for (int t = 0; t < 10; t++) {
        pthread_join(tids[t], NULL);
    }
    printf("DONE! Best VAL_1000 = %.3f (cost=%d, repair=%d)\n", g_best_val, g_best_cost, 1000 - g_best_cost);
    return 0;
}
