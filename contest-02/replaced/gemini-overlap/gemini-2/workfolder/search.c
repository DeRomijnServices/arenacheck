#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <pthread.h>

#include "sim.c"

// Orbits under D4 symmetry around (11.5, 11.5):
// 0 <= ox <= oy <= 11 -> 78 (ox, oy) pairs, 10 z levels -> 780 orbits.
// Orbit state in 0..5:
//   0 = empty
//   1 = wood
//   2 = stone
//   3 = iron
//   4 = checker wood/stone: ((x + y + z) & 1) ? stone : wood
//   5 = checker wood/empty (only at z == 0): ((x + y) & 1) ? empty : wood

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
    // Sort xy_orbits by increasing distance from center (11.5, 11.5)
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

// Convert orbit state table state[78][10] into ordered BlockSpec array.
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
            if (st <= 3) {
                bt = st;
            } else if (st == 4) {
                bt = ((x + y + z) & 1) ? 2 : 1;
            } else if (st == 5) {
                bt = ((x + y + z) & 1) ? 0 : 1;
            }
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

// Persistent thread pool for zero-overhead parallel siege evaluation!
#define NTHREADS 10
static pthread_t workers[NTHREADS];
static pthread_mutex_t pool_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond_start = PTHREAD_COND_INITIALIZER;
static pthread_cond_t cond_done = PTHREAD_COND_INITIALIZER;

static const BlockSpec *g_blocks = NULL;
static int g_n_blocks = 0;
static int g_init_cost = 0;
static const Siege *g_sieges = NULL;
static int g_n_sieges = 0;
static int g_job_id = 0;
static int g_done_count = 0;
static int g_quit = 0;
static long g_partial[NTHREADS];

static void *thread_main(void *arg) {
    int tid = (int)(intptr_t)arg;
    int my_job = 0;
    while (1) {
        pthread_mutex_lock(&pool_mtx);
        while (g_job_id == my_job && !g_quit) {
            pthread_cond_wait(&cond_start, &pool_mtx);
        }
        if (g_quit) {
            pthread_mutex_unlock(&pool_mtx);
            return NULL;
        }
        my_job = g_job_id;
        const BlockSpec *bl = g_blocks;
        int nb = g_n_blocks;
        int ic = g_init_cost;
        const Siege *sg = g_sieges;
        int ns = g_n_sieges;
        pthread_mutex_unlock(&pool_mtx);

        int chunk = ns / NTHREADS;
        int s0 = tid * chunk;
        int s1 = (tid == NTHREADS - 1) ? ns : (tid + 1) * chunk;
        long sum = 0;
        for (int i = s0; i < s1; i++) {
            sum += run_single_siege(nb, bl, ic, &sg[i]);
        }
        g_partial[tid] = sum;

        pthread_mutex_lock(&pool_mtx);
        g_done_count++;
        if (g_done_count == NTHREADS) {
            pthread_cond_signal(&cond_done);
        }
        pthread_mutex_unlock(&pool_mtx);
    }
}

static double eval_parallel(int n_blocks, const BlockSpec *blocks, const Siege *pool, int n_sieges, int *out_cost) {
    int cost = 0;
    int err = validate_fort(n_blocks, blocks, &cost);
    if (out_cost) *out_cost = cost;
    if (err != 0) return -1.0 * err;

    pthread_mutex_lock(&pool_mtx);
    g_blocks = blocks;
    g_n_blocks = n_blocks;
    g_init_cost = cost;
    g_sieges = pool;
    g_n_sieges = n_sieges;
    g_done_count = 0;
    g_job_id++;
    pthread_cond_broadcast(&cond_start);
    while (g_done_count < NTHREADS) {
        pthread_cond_wait(&cond_done, &pool_mtx);
    }
    pthread_mutex_unlock(&pool_mtx);

    long tot = 0;
    for (int t = 0; t < NTHREADS; t++) tot += g_partial[t];
    return (double)tot / (double)n_sieges;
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

int main(void) {
    init_orbits();
    init_col_order();

    for (int t = 0; t < NTHREADS; t++) {
        pthread_create(&workers[t], NULL, thread_main, (void *)(intptr_t)t);
    }

    int N_TRAIN = 200;
    int N_VAL = 1000;
    Siege *train_pool = create_siege_pool(N_TRAIN, 77777ULL);
    Siege *val_pool = create_siege_pool(N_VAL, 999999ULL);

    uint8_t best_state[78][10];
    memset(best_state, 0, sizeof(best_state));
    BlockSpec blocks[5760];

    // Broad structured parametric grid search first to find the best starting basin!
    double best_train = -1.0;
    int best_cost = 0;

    // Test combinations of:
    // - core tower height (2..7) and material (wood, stone, iron, checker)
    // - Ring 4 (8..15) wall height & material, Ring 5 (7..16) wall height & material
    // - Overhangs at z=2..5 around core (10..13 and 9..14)
    // - z=0 ram base: inner ring mat (wood/stone/iron/checker), outer radius & mat (wood/stone/checker)
    int core_hs[] = {3, 4, 5, 6};
    int r4_hs[] = {0, 4, 5, 6, 7};
    int r5_hs[] = {0, 3, 5};
    double z0_r_in[] = {0.0, 4.6, 5.8, 7.0};
    double z0_r_out[] = {5.8, 7.5, 9.5, 11.5, 13.0};
    int z0_in_mats[] = {1, 2, 3, 4};
    int z0_out_mats[] = {1, 4, 5};
    int wall_mats[] = {1, 2, 4};
    int oh_modes[] = {0, 1, 2};

    uint8_t cand[78][10];
    int tested = 0;
    for (int ich = 0; ich < 4; ich++) {
        for (int ir4 = 0; ir4 < 5; ir4++) {
            for (int ir5 = 0; ir5 < 3; ir5++) {
                for (int wm = 0; wm < 3; wm++) {
                    for (int ioh = 0; ioh < 3; ioh++) {
                        for (int izi = 0; izi < 4; izi++) {
                            for (int izo = 0; izo < 5; izo++) {
                                if (z0_r_out[izo] < z0_r_in[izi]) continue;
                                for (int imi = 0; imi < 4; imi++) {
                                    for (int imo = 0; imo < 3; imo++) {
                                        memset(cand, 0, sizeof(cand));
                                        int ch = core_hs[ich];
                                        int r4h = r4_hs[ir4];
                                        int r5h = r5_hs[ir5];
                                        int wmat = wall_mats[wm];

                                        for (int o = 0; o < 78; o++) {
                                            int ox = xy_orbits[o].ox; // <= oy < 12
                                            int oy = xy_orbits[o].oy;
                                            double d = xy_orbits[o].dist;
                                            int cheb = (11 - ox > 11 - oy) ? (11 - ox) : (11 - oy); // 0=core(11,11), 1=10..13, 2=9..14, 3=8..15, 4=7..16

                                            if (cheb == 0) {
                                                for (int z = 2; z < 2 + ch && z < 10; z++) cand[o][z] = (z == 2 + ch - 1 && wmat == 1) ? 2 : wmat;
                                            } else if (cheb >= 3) {
                                                // z = 0 ram shield
                                                if (d <= z0_r_in[izi]) cand[o][0] = z0_in_mats[imi];
                                                else if (d <= z0_r_out[izo]) cand[o][0] = z0_out_mats[imo];

                                                if (cheb == 3 && r4h > 0 && d <= 4.7) {
                                                    if (cand[o][0] == 0 || cand[o][0] == 5) cand[o][0] = 2;
                                                    for (int z = 1; z < r4h; z++) cand[o][z] = wmat;
                                                }
                                                if (cheb == 4 && r5h > 0 && d <= 5.8) {
                                                    if (cand[o][0] == 0 || cand[o][0] == 5) cand[o][0] = wmat;
                                                    for (int z = 1; z < r5h; z++) cand[o][z] = wmat;
                                                }
                                            } else {
                                                // cheb == 1 (10..13) or cheb == 2 (9..14)
                                                if (oh_modes[ioh] == 1 && cheb == 1) {
                                                    cand[o][2] = 2;
                                                    cand[o][3] = wmat;
                                                } else if (oh_modes[ioh] == 2 && cheb <= 2 && oy >= 10) {
                                                    cand[o][1] = 2;
                                                    cand[o][2] = wmat;
                                                    cand[o][3] = wmat;
                                                }
                                            }
                                        }
                                        int nb = build_blocks_from_state(cand, blocks);
                                        int cost = 0;
                                        int err = validate_fort(nb, blocks, &cost);
                                        if (err != 0) continue;
                                        tested++;
                                        double sc = eval_parallel(nb, blocks, train_pool, 80, &cost);
                                        if (sc > best_train) {
                                            // confirm on full N_TRAIN
                                            double sc2 = eval_parallel(nb, blocks, train_pool, N_TRAIN, &cost);
                                            if (sc2 > best_train) {
                                                best_train = sc2;
                                                best_cost = cost;
                                                memcpy(best_state, cand, sizeof(cand));
                                                printf("[Grid %d] train=%.3f cost=%d (rep=%d) ch=%d r4=%d r5=%d wm=%d oh=%d zin=%.1f(%d) zout=%.1f(%d)\n",
                                                       tested, best_train, cost, 1000 - cost, ch, r4h, r5h, wmat, oh_modes[ioh],
                                                       z0_r_in[izi], z0_in_mats[imi], z0_r_out[izo], z0_out_mats[imo]);
                                                fflush(stdout);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    int nb_grid = build_blocks_from_state(best_state, blocks);
    double grid_val = eval_parallel(nb_grid, blocks, val_pool, N_VAL, &best_cost);
    printf("Grid search done (%d valid tested). Best train=%.3f | VAL_1000=%.3f | cost=%d\n", tested, best_train, grid_val, best_cost);
    save_json("best_fort.json", nb_grid, blocks);

    // Phase 2: Simulated Annealing + Coordinate Ascent over all 780 (orbit, z) variables!
    RNG rng;
    rng_seed(&rng, 20261222ULL);
    uint8_t cur_state[78][10];
    memcpy(cur_state, best_state, sizeof(best_state));
    double cur_score = best_train;

    int SA_ITERS = 12000;
    for (int iter = 0; iter < SA_ITERS; iter++) {
        double temp = 0.25 * pow(0.01, (double)iter / (double)SA_ITERS);
        uint8_t next_state[78][10];
        memcpy(next_state, cur_state, sizeof(cur_state));

        int n_mut = (rng_int(&rng, 4) == 0) ? 2 : 1;
        for (int m = 0; m < n_mut; m++) {
            int o = rng_int(&rng, 78);
            int mode = rng_int(&rng, 5);
            if (mode == 0) {
                // Mutate entire column height & material!
                int h = rng_int(&rng, 9);
                int mat = rng_int(&rng, 5); // 0..4
                int z_start = (xy_orbits[o].ox >= 9 && xy_orbits[o].oy >= 9) ? ((xy_orbits[o].ox == 11 && xy_orbits[o].oy == 11) ? 2 : 1) : 0;
                for (int z = z_start; z < 10; z++) {
                    next_state[o][z] = (z < z_start + h) ? mat : 0;
                }
            } else {
                int z = rng_int(&rng, 9);
                int max_st = (z == 0) ? 6 : 5;
                next_state[o][z] = (uint8_t)rng_int(&rng, max_st);
            }
        }

        int nb = build_blocks_from_state(next_state, blocks);
        int cost = 0;
        double sc = eval_parallel(nb, blocks, train_pool, N_TRAIN, &cost);
        if (sc < 0) continue; // invalid

        if (sc >= cur_score || rng_uniform01(&rng) < exp((sc - cur_score) / temp)) {
            cur_score = sc;
            memcpy(cur_state, next_state, sizeof(cur_state));
            if (sc > best_train) {
                best_train = sc;
                best_cost = cost;
                memcpy(best_state, next_state, sizeof(next_state));
                int nb_best = build_blocks_from_state(best_state, blocks);
                double val_sc = eval_parallel(nb_best, blocks, val_pool, N_VAL, &cost);
                printf("[SA iter %d] train=%.3f | VAL_1000=%.3f | cost=%d (rep=%d) blocks=%d\n",
                       iter, best_train, val_sc, cost, 1000 - cost, nb_best);
                fflush(stdout);
                save_json("best_fort.json", nb_best, blocks);
            }
        }
    }

    // Phase 3: Exact deterministic coordinate ascent pass over all 780 cells on 400 sieges!
    Siege *fine_pool = create_siege_pool(400, 314159ULL);
    int nb_best = build_blocks_from_state(best_state, blocks);
    double fine_best = eval_parallel(nb_best, blocks, fine_pool, 400, &best_cost);
    printf("Starting coordinate polish from fine_400=%.3f (cost=%d)\n", fine_best, best_cost);

    for (int pass = 0; pass < 2; pass++) {
        int improved = 0;
        for (int o = 0; o < 78; o++) {
            for (int z = 0; z < 9; z++) {
                uint8_t orig = best_state[o][z];
                int max_st = (z == 0) ? 6 : 5;
                uint8_t win_st = orig;
                for (int st = 0; st < max_st; st++) {
                    if (st == orig) continue;
                    best_state[o][z] = (uint8_t)st;
                    int nb = build_blocks_from_state(best_state, blocks);
                    int cost = 0;
                    double sc = eval_parallel(nb, blocks, fine_pool, 400, &cost);
                    if (sc > fine_best + 1e-9 || (fabs(sc - fine_best) <= 1e-9 && cost < best_cost)) {
                        fine_best = sc;
                        best_cost = cost;
                        win_st = (uint8_t)st;
                        improved++;
                    }
                }
                best_state[o][z] = win_st;
            }
        }
        nb_best = build_blocks_from_state(best_state, blocks);
        double val_sc = eval_parallel(nb_best, blocks, val_pool, N_VAL, &best_cost);
        printf("[Polish pass %d] improved=%d | fine_400=%.3f | VAL_1000=%.3f | cost=%d (rep=%d) blocks=%d\n",
               pass, improved, fine_best, val_sc, best_cost, 1000 - best_cost, nb_best);
        fflush(stdout);
        save_json("best_fort.json", nb_best, blocks);
        if (improved == 0) break;
    }

    pthread_mutex_lock(&pool_mtx);
    g_quit = 1;
    pthread_cond_broadcast(&cond_start);
    pthread_mutex_unlock(&pool_mtx);
    for (int t = 0; t < NTHREADS; t++) pthread_join(workers[t], NULL);
    return 0;
}
