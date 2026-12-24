#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <pthread.h>
#include "sim.c"

#define ND 12
#define NORB_XY 78
#define NORBITS (NORB_XY * GZ)
#define NSTATES 10
#define NTHREADS 8

typedef struct {
    uint8_t state[NORBITS];
    int16_t prio[NORBITS];
} Genome;

static int orb_index(int dx, int dy, int z) {
    if (dy > dx) { int t = dx; dx = dy; dy = t; }
    return z * NORB_XY + (dx * (dx + 1)) / 2 + dy;
}

static void cell_to_d(int x, int y, int *dx, int *dy) {
    int a = (x >= 12) ? (x - 12) : (11 - x);
    int b = (y >= 12) ? (y - 12) : (11 - y);
    if (a >= b) { *dx = a; *dy = b; } else { *dx = b; *dy = a; }
}

static int state_to_block(uint8_t st, int x, int y, int z) {
    int p = (x + y + z) & 1;
    switch (st) {
        case 0: return 0;
        case 1: return 1;
        case 2: return 2;
        case 3: return 3;
        case 4: return p ? 2 : 1;
        case 5: return p ? 1 : 2;
        case 6: return p ? 0 : 1;
        case 7: return p ? 1 : 0;
        case 8: return p ? 0 : 2;
        case 9: return ((x + y + z) % 3 == 0) ? 2 : 1;
        default: return 0;
    }
}

typedef struct {
    int x, y, z, type, key;
} SortBlock;

static int cmp_sblock(const void *a, const void *b) {
    const SortBlock *sa = (const SortBlock *)a;
    const SortBlock *sb = (const SortBlock *)b;
    if (sa->key != sb->key) return (sa->key > sb->key) - (sa->key < sb->key);
    if (sa->z != sb->z) return sa->z - sb->z;
    return 0;
}

static int decode_genome(const Genome *g, int *xs, int *ys, int *zs, int *types) {
    SortBlock sb[NCELLS];
    int n = 0;
    for (int x = 0; x < GX; x++) {
        for (int y = 0; y < GY; y++) {
            int dx, dy;
            cell_to_d(x, y, &dx, &dy);
            int min_key = -1000000;
            for (int z = 0; z < GZ; z++) {
                if (is_core(x, y, z)) continue;
                if (z == 0 && dx <= 2 && dy <= 2) continue;
                int oid = orb_index(dx, dy, z);
                int bt = state_to_block(g->state[oid], x, y, z);
                if (bt > 0) {
                    int k = (int)g->prio[oid] * 16 + z;
                    if (k <= min_key) k = min_key + 1;
                    min_key = k;
                    sb[n].x = x; sb[n].y = y; sb[n].z = z; sb[n].type = bt; sb[n].key = k;
                    n++;
                }
            }
        }
    }
    qsort(sb, n, sizeof(SortBlock), cmp_sblock);
    for (int i = 0; i < n; i++) {
        xs[i] = sb[i].x; ys[i] = sb[i].y; zs[i] = sb[i].z; types[i] = sb[i].type;
    }
    return n;
}

typedef struct {
    int nblocks;
    const int *xs, *ys, *zs, *types;
    int num_sieges;
    uint64_t base_seed;
    double avg;
    int ram_deaths;
} ThreadJob;

static void *thread_worker(void *arg) {
    ThreadJob *job = (ThreadJob *)arg;
    job->avg = simulate_fort(job->nblocks, job->xs, job->ys, job->zs, job->types,
                             job->num_sieges, job->base_seed, NULL, &job->ram_deaths);
    return NULL;
}

static double eval_mt(int nblocks, const int *xs, const int *ys, const int *zs, const int *types,
                      int total_sieges, uint64_t base_seed, int *out_ram) {
    pthread_t th[NTHREADS];
    ThreadJob jobs[NTHREADS];
    int per = total_sieges / NTHREADS;
    for (int t = 0; t < NTHREADS; t++) {
        int cnt = (t == NTHREADS - 1) ? (total_sieges - per * (NTHREADS - 1)) : per;
        jobs[t].nblocks = nblocks;
        jobs[t].xs = xs; jobs[t].ys = ys; jobs[t].zs = zs; jobs[t].types = types;
        jobs[t].num_sieges = cnt;
        jobs[t].base_seed = base_seed + (uint64_t)(t * per) * 1000003ULL;
        jobs[t].ram_deaths = 0;
        pthread_create(&th[t], NULL, thread_worker, &jobs[t]);
    }
    double sum = 0.0;
    int rd = 0;
    for (int t = 0; t < NTHREADS; t++) {
        pthread_join(th[t], NULL);
        sum += jobs[t].avg * jobs[t].num_sieges;
        rd += jobs[t].ram_deaths;
    }
    if (out_ram) *out_ram = rd;
    return sum / (double)total_sieges;
}

static void write_json(const char *path, int n, const int *xs, const int *ys, const int *zs, const int *types) {
    static const char *TNAMES[4] = {"", "wood", "stone", "iron"};
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "{\"blocks\":[");
    for (int i = 0; i < n; i++) {
        if (i > 0) fprintf(f, ",");
        fprintf(f, "{\"x\":%d,\"y\":%d,\"z\":%d,\"type\":\"%s\"}", xs[i], ys[i], zs[i], TNAMES[types[i]]);
    }
    fprintf(f, "]}\n");
    fclose(f);
}

static void init_seed0(Genome *g) {
    memset(g->state, 0, sizeof(g->state));
    for (int z = 0; z < GZ; z++) {
        for (int dx = 0; dx < ND; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                int oid = orb_index(dx, dy, z);
                int p = dx * 20 + dy * 5 + z * 8;
                if (dx <= 1 && z <= 3) p -= 100;
                if (z == 0 && dx <= 5 && dy <= 2) p -= 30;
                g->prio[oid] = (int16_t)p;
            }
        }
    }
    // Start with a leaner-budget cantilevered citadel (~580 coins) so coordinate ascent can both add AND convert freely!
    for (int dx = 3; dx <= 7; dx++) {
        for (int dy = 0; dy <= dx; dy++) {
            if (dx <= 4 && dy <= 3) g->state[orb_index(dx, dy, 0)] = 2;
            else if (dy <= 2) g->state[orb_index(dx, dy, 0)] = 4; // checker wood/stone!
            else if (dx <= 6 && dy <= 4) g->state[orb_index(dx, dy, 0)] = 6; // checker wood/empty!
        }
    }
    for (int dy = 0; dy <= 1; dy++) {
        g->state[orb_index(3, dy, 1)] = 2;
        g->state[orb_index(2, dy, 1)] = 2;
        g->state[orb_index(1, dy, 1)] = 1; // wood under thick cap!
        g->state[orb_index(3, dy, 2)] = 4;
        g->state[orb_index(2, dy, 2)] = 2;
        g->state[orb_index(2, dy, 3)] = 4;
    }
    g->state[orb_index(1, 1, 1)] = 2;
    g->state[orb_index(0, 0, 2)] = 2;
    g->state[orb_index(1, 0, 2)] = 2;
    g->state[orb_index(1, 1, 2)] = 2;
    g->state[orb_index(0, 0, 3)] = 1;
    g->state[orb_index(1, 0, 3)] = 4;
    g->state[orb_index(1, 1, 3)] = 4;
    g->state[orb_index(0, 0, 4)] = 2;
    g->state[orb_index(1, 0, 4)] = 2;
    g->state[orb_index(1, 1, 4)] = 2;
}

int main(int argc, char **argv) {
    double max_sec = (argc > 1) ? atof(argv[1]) : 90.0;
    struct timespec t0, tn;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    // Build active orbit list
    int active_orbs[256];
    int n_active = 0;
    // Inner citadel first (most impactful!)
    for (int z = 1; z <= 6; z++) {
        for (int dx = 0; dx <= 5; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                if (z <= 1 && dx == 0 && dy == 0) continue;
                active_orbs[n_active++] = orb_index(dx, dy, z);
            }
        }
    }
    // Ground ram zone next
    for (int dx = 3; dx <= 10; dx++) {
        for (int dy = 0; dy <= dx; dy++) {
            active_orbs[n_active++] = orb_index(dx, dy, 0);
        }
    }

    int xs[NCELLS], ys[NCELLS], zs[NCELLS], types[NCELLS];
    Genome cur;
    init_seed0(&cur);

    int nb = decode_genome(&cur, xs, ys, zs, types);
    int cost = 0;
    int err = validate_fort(nb, xs, ys, zs, types, &cost);
    if (err != 0) {
        printf("Init invalid err=%d cost=%d\n", err, cost);
        return 1;
    }

    int NSIEGES = 640;
    uint64_t TRAIN_SEED = 314159ULL;
    uint64_t VAL_SEED = 2718281ULL;

    double best_score = eval_mt(nb, xs, ys, zs, types, NSIEGES, TRAIN_SEED, NULL);
    int ram_d = 0;
    double val_score = eval_mt(nb, xs, ys, zs, types, 2000, VAL_SEED, &ram_d);
    printf("Start: train640=%.3f val2000=%.3f (ram_d=%d/2000) cost=%d (rep=%d) n=%d active_orbs=%d\n",
           best_score, val_score, ram_d, cost, 1000 - cost, nb, n_active);
    fflush(stdout);
    write_json("best_hc.json", nb, xs, ys, zs, types);

    RNG rng;
    rng_seed(&rng, 7777777ULL);

    for (int pass = 1; pass <= 20; pass++) {
        int improved = 0;

        // Shuffle active_orbs order each pass
        for (int i = n_active - 1; i > 0; i--) {
            int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
            int tmp = active_orbs[i]; active_orbs[i] = active_orbs[j]; active_orbs[j] = tmp;
        }

        // Phase A: Exhaustive single-orbit state sweep across all 10 states
        for (int idx = 0; idx < n_active; idx++) {
            clock_gettime(CLOCK_MONOTONIC, &tn);
            if ((tn.tv_sec - t0.tv_sec) + 1e-9 * (tn.tv_nsec - t0.tv_nsec) >= max_sec) goto done;

            int oid = active_orbs[idx];
            uint8_t orig_st = cur.state[oid];
            uint8_t win_st = orig_st;
            double win_sc = best_score;

            for (uint8_t st = 0; st < NSTATES; st++) {
                if (st == orig_st) continue;
                cur.state[oid] = st;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                int c_cost = 0;
                if (validate_fort(c_nb, xs, ys, zs, types, &c_cost) != 0) continue;

                double sc = eval_mt(c_nb, xs, ys, zs, types, NSIEGES, TRAIN_SEED, NULL);
                if (sc > win_sc + 1e-6) {
                    win_sc = sc;
                    win_st = st;
                }
            }
            cur.state[oid] = win_st;
            if (win_st != orig_st) {
                best_score = win_sc;
                improved++;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                int c_cost = 0;
                validate_fort(c_nb, xs, ys, zs, types, &c_cost);
                write_json("best_hc.json", c_nb, xs, ys, zs, types);
                printf("  [P%d state %d/%d] train640=%.3f cost=%d (rep=%d) n=%d (oid=%d: %d->%d)\n",
                       pass, idx, n_active, best_score, c_cost, 1000 - c_cost, c_nb, oid, orig_st, win_st);
                fflush(stdout);
            }
        }

        // Phase B: Repair priority coordinate sweep on non-empty orbits!
        static const int16_t PRIO_LEVELS[7] = {-200, -100, -40, 0, 40, 100, 200};
        for (int idx = 0; idx < n_active; idx++) {
            clock_gettime(CLOCK_MONOTONIC, &tn);
            if ((tn.tv_sec - t0.tv_sec) + 1e-9 * (tn.tv_nsec - t0.tv_nsec) >= max_sec) goto done;

            int oid = active_orbs[idx];
            if (cur.state[oid] == 0) continue;
            int16_t orig_p = cur.prio[oid];
            int16_t win_p = orig_p;
            double win_sc = best_score;

            for (int k = 0; k < 7; k++) {
                int16_t p = PRIO_LEVELS[k];
                if (p == orig_p) continue;
                cur.prio[oid] = p;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                double sc = eval_mt(c_nb, xs, ys, zs, types, NSIEGES, TRAIN_SEED, NULL);
                if (sc > win_sc + 1e-6) {
                    win_sc = sc;
                    win_p = p;
                }
            }
            cur.prio[oid] = win_p;
            if (win_p != orig_p) {
                best_score = win_sc;
                improved++;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                int c_cost = 0;
                validate_fort(c_nb, xs, ys, zs, types, &c_cost);
                write_json("best_hc.json", c_nb, xs, ys, zs, types);
                printf("  [P%d prio  %d/%d] train640=%.3f cost=%d (oid=%d prio %d->%d)\n",
                       pass, idx, n_active, best_score, c_cost, oid, orig_p, win_p);
                fflush(stdout);
            }
        }

        // Phase C: 300 random 2-orbit / 3-orbit jump moves to escape local optima!
        for (int j = 0; j < 300; j++) {
            clock_gettime(CLOCK_MONOTONIC, &tn);
            if ((tn.tv_sec - t0.tv_sec) + 1e-9 * (tn.tv_nsec - t0.tv_nsec) >= max_sec) goto done;

            Genome cand = cur;
            int nm = 2 + (int)(rng_next(&rng) & 1);
            for (int m = 0; m < nm; m++) {
                int oid = active_orbs[rng_next(&rng) % n_active];
                cand.state[oid] = (uint8_t)(rng_next(&rng) % NSTATES);
            }
            int c_nb = decode_genome(&cand, xs, ys, zs, types);
            int c_cost = 0;
            if (validate_fort(c_nb, xs, ys, zs, types, &c_cost) != 0) continue;
            double sc = eval_mt(c_nb, xs, ys, zs, types, NSIEGES, TRAIN_SEED, NULL);
            if (sc > best_score + 1e-6) {
                cur = cand;
                best_score = sc;
                improved++;
                write_json("best_hc.json", c_nb, xs, ys, zs, types);
                printf("  [P%d jump  %d] train640=%.3f cost=%d (rep=%d) n=%d\n",
                       pass, j, best_score, c_cost, 1000 - c_cost, c_nb);
                fflush(stdout);
            }
        }

        int c_nb = decode_genome(&cur, xs, ys, zs, types);
        int c_cost = 0;
        validate_fort(c_nb, xs, ys, zs, types, &c_cost);
        val_score = eval_mt(c_nb, xs, ys, zs, types, 2000, VAL_SEED, &ram_d);
        printf("=== End Pass %d (improved=%d): train640=%.3f | val2000=%.3f (ram_d=%d/2000) | cost=%d (rep=%d) n=%d ===\n",
               pass, improved, best_score, val_score, ram_d, c_cost, 1000 - c_cost, c_nb);
        fflush(stdout);
        if (improved == 0) {
            // Rotate training seed slightly or increase NSIEGES to refine further!
            NSIEGES = 1280;
            best_score = eval_mt(c_nb, xs, ys, zs, types, NSIEGES, TRAIN_SEED, NULL);
        }
    }

done:
    nb = decode_genome(&cur, xs, ys, zs, types);
    validate_fort(nb, xs, ys, zs, types, &cost);
    val_score = eval_mt(nb, xs, ys, zs, types, 4000, VAL_SEED, &ram_d);
    printf("FINAL: train=%.3f | val4000=%.3f (ram_d=%d/4000) | cost=%d (rep=%d) n=%d\n",
           best_score, val_score, ram_d, cost, 1000 - cost, nb);
    write_json("best_hc.json", nb, xs, ys, zs, types);
    return 0;
}
