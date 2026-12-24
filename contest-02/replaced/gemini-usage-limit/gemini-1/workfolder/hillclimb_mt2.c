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

static void init_from_best_hc(Genome *g) {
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
    for (int dx = 3; dx <= 7; dx++) {
        for (int dy = 0; dy <= dx; dy++) {
            if (dx <= 4 && dy <= 3) g->state[orb_index(dx, dy, 0)] = 2;
            else if (dy <= 2) g->state[orb_index(dx, dy, 0)] = 4;
            else if (dx <= 6 && dy <= 4) g->state[orb_index(dx, dy, 0)] = 6;
        }
    }
    for (int dy = 0; dy <= 1; dy++) {
        g->state[orb_index(3, dy, 1)] = 2;
        g->state[orb_index(2, dy, 1)] = 2;
        g->state[orb_index(1, dy, 1)] = 1;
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

    // Replay exact 22 winning moves from Pass 1:
    g->state[88] = 6; g->state[240] = 2; g->state[8] = 3; g->state[29] = 1;
    g->state[162] = 1; g->state[14] = 7; g->state[15] = 2; g->state[25] = 0;
    g->state[160] = 4; g->state[46] = 7; g->state[81] = 1; g->state[161] = 8;
    g->state[20] = 8; g->state[85] = 4; g->state[40] = 7; g->state[237] = 2;
    g->state[234] = 4; g->state[315] = 6; g->state[55] = 6; g->state[235] = 2;
    g->prio[8] = -40; g->prio[6] = -200;
}

int main(int argc, char **argv) {
    double max_sec = (argc > 1) ? atof(argv[1]) : 45.0;
    struct timespec t0, tn;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    int active_orbs[256];
    int n_active = 0;
    for (int z = 1; z <= 6; z++) {
        for (int dx = 0; dx <= 5; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                if (z <= 1 && dx == 0 && dy == 0) continue;
                active_orbs[n_active++] = orb_index(dx, dy, z);
            }
        }
    }
    for (int dx = 3; dx <= 10; dx++) {
        for (int dy = 0; dy <= dx; dy++) {
            active_orbs[n_active++] = orb_index(dx, dy, 0);
        }
    }

    int xs[NCELLS], ys[NCELLS], zs[NCELLS], types[NCELLS];
    Genome cur;
    init_from_best_hc(&cur);

    int nb = decode_genome(&cur, xs, ys, zs, types);
    int cost = 0;
    validate_fort(nb, xs, ys, zs, types, &cost);

    // Use a fresh, larger 800-siege training set + 160-siege fast prefilter!
    int NFAST = 160;
    int NTRAIN = 800;
    uint64_t TRAIN_SEED = 5555555ULL;
    uint64_t VAL_SEED = 9999991ULL;

    double cur_fast = eval_mt(nb, xs, ys, zs, types, NFAST, TRAIN_SEED, NULL);
    double best_score = eval_mt(nb, xs, ys, zs, types, NTRAIN, TRAIN_SEED, NULL);
    int ram_d = 0;
    double val_score = eval_mt(nb, xs, ys, zs, types, 3000, VAL_SEED, &ram_d);
    printf("Resume: train800=%.3f val3000=%.3f (ram_d=%d/3000) cost=%d (rep=%d) n=%d\n",
           best_score, val_score, ram_d, cost, 1000 - cost, nb);
    fflush(stdout);
    write_json("best_hc2.json", nb, xs, ys, zs, types);

    RNG rng;
    rng_seed(&rng, 2026122199ULL);

    for (int pass = 1; pass <= 10; pass++) {
        int improved = 0;

        // Phase A: Priority sweep FIRST (finished only 34/185 earlier!)
        static const int16_t PRIO_LEVELS[8] = {-300, -180, -90, -30, 15, 60, 140, 260};
        for (int idx = 0; idx < n_active; idx++) {
            clock_gettime(CLOCK_MONOTONIC, &tn);
            if ((tn.tv_sec - t0.tv_sec) + 1e-9 * (tn.tv_nsec - t0.tv_nsec) >= max_sec) goto done;

            int oid = active_orbs[idx];
            if (cur.state[oid] == 0) continue;
            int16_t orig_p = cur.prio[oid];
            int16_t win_p = orig_p;
            double win_sc = best_score;
            double win_fast = cur_fast;

            for (int k = 0; k < 8; k++) {
                int16_t p = PRIO_LEVELS[k];
                if (p == orig_p) continue;
                cur.prio[oid] = p;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                double fsc = eval_mt(c_nb, xs, ys, zs, types, NFAST, TRAIN_SEED, NULL);
                if (fsc < cur_fast - 0.12) continue;
                double sc = eval_mt(c_nb, xs, ys, zs, types, NTRAIN, TRAIN_SEED, NULL);
                if (sc > win_sc + 1e-6) {
                    win_sc = sc; win_p = p; win_fast = fsc;
                }
            }
            cur.prio[oid] = win_p;
            if (win_p != orig_p) {
                best_score = win_sc; cur_fast = win_fast; improved++;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                int c_cost = 0; validate_fort(c_nb, xs, ys, zs, types, &c_cost);
                write_json("best_hc2.json", c_nb, xs, ys, zs, types);
                printf("  [P%d prio %d] train800=%.3f cost=%d (oid=%d prio %d->%d)\n",
                       pass, idx, best_score, c_cost, oid, orig_p, win_p);
                fflush(stdout);
            }
        }

        // Phase B: Shuffle & sweep all 10 states of every active orbit
        for (int i = n_active - 1; i > 0; i--) {
            int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
            int tmp = active_orbs[i]; active_orbs[i] = active_orbs[j]; active_orbs[j] = tmp;
        }
        for (int idx = 0; idx < n_active; idx++) {
            clock_gettime(CLOCK_MONOTONIC, &tn);
            if ((tn.tv_sec - t0.tv_sec) + 1e-9 * (tn.tv_nsec - t0.tv_nsec) >= max_sec) goto done;

            int oid = active_orbs[idx];
            uint8_t orig_st = cur.state[oid];
            uint8_t win_st = orig_st;
            double win_sc = best_score;
            double win_fast = cur_fast;

            for (uint8_t st = 0; st < NSTATES; st++) {
                if (st == orig_st) continue;
                cur.state[oid] = st;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                int c_cost = 0;
                if (validate_fort(c_nb, xs, ys, zs, types, &c_cost) != 0) continue;
                double fsc = eval_mt(c_nb, xs, ys, zs, types, NFAST, TRAIN_SEED, NULL);
                if (fsc < cur_fast - 0.18) continue;
                double sc = eval_mt(c_nb, xs, ys, zs, types, NTRAIN, TRAIN_SEED, NULL);
                if (sc > win_sc + 1e-6) {
                    win_sc = sc; win_st = st; win_fast = fsc;
                }
            }
            cur.state[oid] = win_st;
            if (win_st != orig_st) {
                best_score = win_sc; cur_fast = win_fast; improved++;
                int c_nb = decode_genome(&cur, xs, ys, zs, types);
                int c_cost = 0; validate_fort(c_nb, xs, ys, zs, types, &c_cost);
                write_json("best_hc2.json", c_nb, xs, ys, zs, types);
                printf("  [P%d state %d] train800=%.3f cost=%d (rep=%d) n=%d (oid=%d: %d->%d)\n",
                       pass, idx, best_score, c_cost, 1000 - c_cost, c_nb, oid, orig_st, win_st);
                fflush(stdout);
            }
        }

        // Phase C: 600 paired 2-orbit swaps (one non-empty orbit changed + one orbit changed)
        int occupied[256], n_occ = 0;
        for (int i = 0; i < n_active; i++) if (cur.state[active_orbs[i]] != 0) occupied[n_occ++] = active_orbs[i];

        for (int j = 0; j < 600 && n_occ > 0; j++) {
            clock_gettime(CLOCK_MONOTONIC, &tn);
            if ((tn.tv_sec - t0.tv_sec) + 1e-9 * (tn.tv_nsec - t0.tv_nsec) >= max_sec) goto done;

            Genome cand = cur;
            int o1 = occupied[rng_next(&rng) % n_occ];
            int o2 = active_orbs[rng_next(&rng) % n_active];
            cand.state[o1] = (uint8_t)(rng_next(&rng) % NSTATES);
            cand.state[o2] = (uint8_t)(rng_next(&rng) % NSTATES);

            int c_nb = decode_genome(&cand, xs, ys, zs, types);
            int c_cost = 0;
            if (validate_fort(c_nb, xs, ys, zs, types, &c_cost) != 0) continue;
            double fsc = eval_mt(c_nb, xs, ys, zs, types, NFAST, TRAIN_SEED, NULL);
            if (fsc < cur_fast - 0.15) continue;
            double sc = eval_mt(c_nb, xs, ys, zs, types, NTRAIN, TRAIN_SEED, NULL);
            if (sc > best_score + 1e-6) {
                cur = cand; best_score = sc; cur_fast = fsc; improved++;
                write_json("best_hc2.json", c_nb, xs, ys, zs, types);
                printf("  [P%d swap %d] train800=%.3f cost=%d (rep=%d) n=%d\n",
                       pass, j, best_score, c_cost, 1000 - c_cost, c_nb);
                fflush(stdout);
            }
        }

        int c_nb = decode_genome(&cur, xs, ys, zs, types);
        int c_cost = 0; validate_fort(c_nb, xs, ys, zs, types, &c_cost);
        val_score = eval_mt(c_nb, xs, ys, zs, types, 3000, VAL_SEED, &ram_d);
        printf("=== Pass %d done (imp=%d): train800=%.3f | val3000=%.3f (ram_d=%d/3000) | cost=%d (rep=%d) n=%d ===\n",
               pass, improved, best_score, val_score, ram_d, c_cost, 1000 - c_cost, c_nb);
        fflush(stdout);
        if (improved == 0) break;
    }

done:
    nb = decode_genome(&cur, xs, ys, zs, types);
    validate_fort(nb, xs, ys, zs, types, &cost);
    val_score = eval_mt(nb, xs, ys, zs, types, 5000, VAL_SEED, &ram_d);
    printf("FINAL2: train800=%.3f | val5000=%.3f (ram_d=%d/5000) | cost=%d (rep=%d) n=%d\n",
           best_score, val_score, ram_d, cost, 1000 - cost, nb);
    write_json("best_hc2.json", nb, xs, ys, zs, types);
    return 0;
}
