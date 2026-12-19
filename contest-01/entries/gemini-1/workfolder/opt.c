#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>

#include "sim.c"

#define MAX_OPT_Z 8
#define NORBITS_XY 78
#define NSTATES 8

static int orbit_id_table[NX][NY];
static int orbit_a[NORBITS_XY];
static int orbit_b[NORBITS_XY];

static void init_orbits(void) {
    int idx = 0;
    for (int a = 0; a < 12; a++) {
        for (int b = a; b < 12; b++) {
            orbit_a[idx] = a;
            orbit_b[idx] = b;
            for (int x = 0; x < NX; x++) {
                int dx = (x <= 11) ? (11 - x) : (x - 12);
                for (int y = 0; y < NY; y++) {
                    int dy = (y <= 11) ? (11 - y) : (y - 12);
                    int lo = (dx < dy) ? dx : dy;
                    int hi = (dx < dy) ? dy : dx;
                    if (lo == a && hi == b) {
                        orbit_id_table[x][y] = idx;
                    }
                }
            }
            idx++;
        }
    }
}

// Orbit states:
// 0 = empty
// 1 = wood
// 2 = stone
// 3 = iron
// 4 = checker ((x+y+z)&1 ? wood : stone)
// 5 = checker ((x+y+z)&1 ? stone : wood)
// 6 = sparse wood ((x+y)&1 == 0 ? wood : empty)
// 7 = sparse stone ((x+y)&1 == 0 ? stone : empty)

typedef struct {
    uint8_t state[MAX_OPT_Z][NORBITS_XY];
    int8_t prio_adj[MAX_OPT_Z][NORBITS_XY]; // -4..+4 repair priority adjustment per orbit
    double z_weight;
    int allow_overhang; // 0 = strict column repairable, 1 = allow supported overhangs
} Genome;

typedef struct {
    BlockSpec b;
    double prio;
} PrioBlock;

static int cmp_prio(const void *p1, const void *p2) {
    const PrioBlock *a = (const PrioBlock *)p1;
    const PrioBlock *b = (const PrioBlock *)p2;
    if (a->prio < b->prio) return -1;
    if (a->prio > b->prio) return 1;
    if (a->b.z != b->b.z) return (int)a->b.z - (int)b->b.z;
    return 0;
}

static int decode_genome(const Genome *g, BlockSpec *out_blocks, int *out_cost) {
    uint8_t grid[NZ][NY][NX];
    memset(grid, 0, sizeof(grid));

    for (int z = 0; z < MAX_OPT_Z; z++) {
        for (int y = 0; y < NY; y++) {
            for (int x = 0; x < NX; x++) {
                if (is_core(x, y, z)) continue;
                int oid = orbit_id_table[x][y];
                uint8_t st = g->state[z][oid];
                uint8_t bt = 0;
                if (st == 1) bt = 1;
                else if (st == 2) bt = 2;
                else if (st == 3) bt = 3;
                else if (st == 4) bt = ((x + y + z) & 1) ? 1 : 2;
                else if (st == 5) bt = ((x + y + z) & 1) ? 2 : 1;
                else if (st == 6) bt = (((x + y) & 1) == 0) ? 1 : 0;
                else if (st == 7) bt = (((x + y) & 1) == 0) ? 2 : 0;

                if (bt != 0) {
                    if (!g->allow_overhang) {
                        if (z == 0 || is_core(x, y, z - 1) || grid[z - 1][y][x] != 0) {
                            grid[z][y][x] = bt;
                        }
                    } else {
                        grid[z][y][x] = bt;
                    }
                }
            }
        }
    }

    if (g->allow_overhang) {
        // Prune any unsupported blocks using enforce_support
        uint8_t flat_t[NCELLS];
        int16_t flat_hp[NCELLS];
        memset(flat_t, 0, sizeof(flat_t));
        memset(flat_hp, 0, sizeof(flat_hp));
        for (int z = 0; z < MAX_OPT_Z; z++)
            for (int y = 0; y < NY; y++)
                for (int x = 0; x < NX; x++)
                    if (grid[z][y][x]) {
                        int c = cell_idx(x, y, z);
                        flat_t[c] = grid[z][y][x];
                        flat_hp[c] = 1;
                    }
        enforce_support(flat_t, flat_hp);
        for (int z = 0; z < MAX_OPT_Z; z++)
            for (int y = 0; y < NY; y++)
                for (int x = 0; x < NX; x++)
                    grid[z][y][x] = flat_t[cell_idx(x, y, z)];
    }

    PrioBlock pbs[NCELLS];
    int n = 0;
    int cost = 0;
    for (int y = 0; y < NY; y++) {
        for (int x = 0; x < NX; x++) {
            double rxy = hypot((double)x + 0.5 - 12.0, (double)y + 0.5 - 12.0);
            int oid = orbit_id_table[x][y];
            double prev_p = -1e9;
            for (int z = 0; z < MAX_OPT_Z; z++) {
                uint8_t bt = grid[z][y][x];
                if (bt == 0) continue;
                cost += BLOCK_COST[bt];
                double p = rxy + g->z_weight * (z > 1 ? (z - 1) : 0) + 0.35 * g->prio_adj[z][oid] + 0.001 * z;
                // CRITICAL: within the same (x, y) column, lower z MUST appear before higher z so vertical repair succeeds!
                if (p <= prev_p) p = prev_p + 0.0001;
                prev_p = p;
                pbs[n].b.x = (uint8_t)x;
                pbs[n].b.y = (uint8_t)y;
                pbs[n].b.z = (uint8_t)z;
                pbs[n].b.type = bt;
                pbs[n].prio = p;
                n++;
            }
        }
    }

    *out_cost = cost;
    if (cost > 1000 || n == 0) return -1;

    qsort(pbs, n, sizeof(PrioBlock), cmp_prio);
    for (int i = 0; i < n; i++) out_blocks[i] = pbs[i].b;
    return n;
}

static void write_json(const char *path, const BlockSpec *blocks, int n) {
    const char *tnames[4] = {"", "wood", "stone", "iron"};
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "{\"blocks\":[");
    for (int i = 0; i < n; i++) {
        fprintf(f, "%s{\"x\":%d,\"y\":%d,\"z\":%d,\"type\":\"%s\"}",
                (i == 0 ? "" : ","), blocks[i].x, blocks[i].y, blocks[i].z, tnames[blocks[i].type]);
    }
    fprintf(f, "]}\n");
    fclose(f);
}

int main(int argc, char **argv) {
    int sa_seconds = (argc > 1) ? atoi(argv[1]) : 25;
    init_orbits();

    printf("Building banks (800 train, 2500 val)...\n");
    SimBank *train_bank = create_bank(800, 31415926ULL);
    SimBank *val_bank   = create_bank(2500, 20261219ULL);
    rng_seed(135792468ULL);

    SimBank fast_bank = *train_bank;
    fast_bank.num_sieges = 120;
    SimBank med_bank = *train_bank;
    med_bank.num_sieges = 350;

    // Seed with the 11.25 all-stone profile [6.2, 3.2, 2.9, 2.6, 1.9]
    Genome best_g;
    memset(&best_g, 0, sizeof(Genome));
    best_g.z_weight = 0.35;
    best_g.allow_overhang = 0;
    double r_prof[5] = {6.2, 3.2, 2.9, 2.6, 1.9};
    for (int z = 0; z < 5; z++) {
        for (int oid = 0; oid < NORBITS_XY; oid++) {
            double r = hypot(orbit_a[oid] + 0.5, orbit_b[oid] + 0.5);
            if (r <= r_prof[z]) best_g.state[z][oid] = 2;
        }
    }

    BlockSpec blocks[NCELLS];
    int cost = 0;
    int nb = decode_genome(&best_g, blocks, &cost);
    double best_score = evaluate_fort(train_bank, blocks, nb, NULL);
    DiagStats vd0;
    evaluate_fort_diag(val_bank, blocks, nb, NULL, &vd0);
    printf("Seed: blocks=%d cost=%d train800=%.3f val2500=%.3f +- %.3f\n",
           nb, cost, best_score, vd0.mean_waves, vd0.se_waves);
    write_json("best_opt.json", blocks, nb);

    Genome cur_g = best_g;
    double cur_score = best_score;

    time_t t0 = time(NULL);
    int iters = 0;
    while (time(NULL) - t0 < sa_seconds) {
        double prog = (double)(time(NULL) - t0) / (double)sa_seconds;
        double temp = 0.08 * pow(0.03, prog);

        Genome cand = cur_g;
        int nmut = 1 + (int)(rng_next() % 2);
        if ((rng_next() % 8) == 0) nmut = 3;

        for (int m = 0; m < nmut; m++) {
            uint64_t rtype = rng_next() % 100;
            if (rtype < 6) {
                double wopts[7] = {0.0, 0.15, 0.35, 0.6, 1.0, 1.6, 2.5};
                cand.z_weight = wopts[rng_next() % 7];
            } else if (rtype < 10) {
                cand.allow_overhang = (int)(rng_next() & 1);
            } else if (rtype < 25) {
                int z = (int)(rng_next() % 6);
                int oid = (int)(rng_next() % NORBITS_XY);
                cand.prio_adj[z][oid] = (int8_t)((int)(rng_next() % 9) - 4);
            } else {
                int z;
                uint64_t rz = rng_next() % 100;
                if (rz < 34) z = 0;
                else if (rz < 54) z = 1;
                else if (rz < 70) z = 2;
                else if (rz < 83) z = 3;
                else if (rz < 92) z = 4;
                else if (rz < 97) z = 5;
                else z = 6 + (int)(rng_next() & 1);

                int oid;
                if (z >= 1 && (rng_next() % 100) < 90) {
                    do { oid = (int)(rng_next() % NORBITS_XY); } while (orbit_b[oid] > 6);
                } else {
                    oid = (int)(rng_next() % NORBITS_XY);
                }
                cand.state[z][oid] = (uint8_t)(rng_next() % NSTATES);
            }
        }

        int ccost = 0;
        int cnb = decode_genome(&cand, blocks, &ccost);
        if (cnb <= 0 || ccost > 1000) continue;
        iters++;

        double s1 = evaluate_fort(&fast_bank, blocks, cnb, NULL);
        if (s1 < cur_score - 0.55) continue;
        double s2 = evaluate_fort(&med_bank, blocks, cnb, NULL);
        if (s2 < cur_score - 0.25) continue;

        double sc = evaluate_fort(train_bank, blocks, cnb, NULL);
        double diff = sc - cur_score;
        if (diff >= 0.0 || ((rng_next() >> 11) * 0x1.0p-53) < exp(diff / temp)) {
            cur_g = cand;
            cur_score = sc;
            if (sc > best_score) {
                best_score = sc;
                best_g = cand;
                DiagStats vd;
                evaluate_fort_diag(val_bank, blocks, cnb, NULL, &vd);
                printf("[SA %2lds it=%d] train=%.3f | val2500=%.3f +- %.3f | cost=%d blk=%d ovh=%d | coinsL=%.1f ramD=%d bldD=%d no$=%d\n",
                       (long)(time(NULL) - t0), iters, best_score,
                       vd.mean_waves, vd.se_waves, ccost, cnb, cand.allow_overhang,
                       vd.mean_coins_left, vd.ram_deaths, vd.boulder_deaths, vd.out_of_coins);
                fflush(stdout);
                if (validate_fort(blocks, cnb) == 0) write_json("best_opt.json", blocks, cnb);
            }
        }
    }

    // Phase 2: Exact coordinate-ascent polish over all active orbits!
    printf("\nStarting greedy coordinate-ascent polish...\n");
    for (int pass = 0; pass < 3; pass++) {
        int improved = 0;
        for (int z = 0; z < 7; z++) {
            for (int oid = 0; oid < NORBITS_XY; oid++) {
                if (z >= 1 && orbit_b[oid] > 6) continue;
                uint8_t orig = best_g.state[z][oid];
                for (uint8_t st = 0; st < NSTATES; st++) {
                    if (st == orig) continue;
                    Genome cand = best_g;
                    cand.state[z][oid] = st;
                    int ccost = 0;
                    int cnb = decode_genome(&cand, blocks, &ccost);
                    if (cnb <= 0 || ccost > 1000) continue;
                    double s1 = evaluate_fort(&fast_bank, blocks, cnb, NULL);
                    if (s1 < best_score - 0.25) continue;
                    double sc = evaluate_fort(train_bank, blocks, cnb, NULL);
                    if (sc > best_score + 0.005) {
                        best_score = sc;
                        best_g = cand;
                        improved++;
                        DiagStats vd;
                        evaluate_fort_diag(val_bank, blocks, cnb, NULL, &vd);
                        printf("[GD pass=%d z=%d oid=%d->%d] train=%.3f | val2500=%.3f +- %.3f | cost=%d blk=%d | ramD=%d bldD=%d no$=%d\n",
                               pass, z, oid, st, best_score, vd.mean_waves, vd.se_waves, ccost, cnb,
                               vd.ram_deaths, vd.boulder_deaths, vd.out_of_coins);
                        fflush(stdout);
                        if (validate_fort(blocks, cnb) == 0) write_json("best_opt.json", blocks, cnb);
                    }
                }
            }
        }
        if (!improved) break;
    }

    int fcost = 0;
    int fnb = decode_genome(&best_g, blocks, &fcost);
    DiagStats fd;
    evaluate_fort_diag(val_bank, blocks, fnb, NULL, &fd);
    printf("\nFINAL BEST: train800=%.3f | val2500=%.3f +- %.3f | cost=%d blk=%d valid=%d\n",
           best_score, fd.mean_waves, fd.se_waves, fcost, fnb, validate_fort(blocks, fnb));
    if (validate_fort(blocks, fnb) == 0) write_json("best_opt.json", blocks, fnb);
    return 0;
}
