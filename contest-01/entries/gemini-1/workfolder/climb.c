#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>

#include "sim.c"

#define MAX_OPT_Z 7
#define NORBITS_XY 78
// States:
// 0 = empty
// 1 = wood
// 2 = stone
// 3 = iron
// 4 = checkerA ((x+y+z)&1 ? wood : stone)
// 5 = checkerB ((x+y+z)&1 ? stone : wood)
// 6 = wood_with_cardinal_stone ((x==11||x==12||y==11||y==12) ? stone : wood) -> firebreak wood!
// 7 = sparse_wood (((x+y)&1)==0 ? wood : empty)
#define NSTATES 8

static int orbit_id_table[NX][NY];
static int orbit_a[NORBITS_XY];
static int orbit_b[NORBITS_XY];
static double orbit_r[NORBITS_XY];

static void init_orbits(void) {
    int idx = 0;
    for (int a = 0; a < 12; a++) {
        for (int b = a; b < 12; b++) {
            orbit_a[idx] = a;
            orbit_b[idx] = b;
            orbit_r[idx] = hypot((double)a + 0.5, (double)b + 0.5);
            for (int x = 0; x < NX; x++) {
                int dx = (x <= 11) ? (11 - x) : (x - 12);
                int y_dy;
                for (int y = 0; y < NY; y++) {
                    y_dy = (y <= 11) ? (11 - y) : (y - 12);
                    int lo = (dx < y_dy) ? dx : y_dy;
                    int hi = (dx < y_dy) ? y_dy : dx;
                    if (lo == a && hi == b) orbit_id_table[x][y] = idx;
                }
            }
            idx++;
        }
    }
}

typedef struct {
    uint8_t state[MAX_OPT_Z][NORBITS_XY];
    int8_t prio_adj[MAX_OPT_Z][NORBITS_XY];
    double z_weight;
    double l1_mix; // 0.0 = Euclidean rxy, 1.0 = L1 dx+dy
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
                else if (st == 6) bt = (x == 11 || x == 12 || y == 11 || y == 12) ? 2 : 1;
                else if (st == 7) bt = (((x + y) & 1) == 0) ? 1 : 0;

                if (bt != 0) {
                    if (z == 0 || is_core(x, y, z - 1) || grid[z - 1][y][x] != 0) {
                        grid[z][y][x] = bt;
                    }
                }
            }
        }
    }

    PrioBlock pbs[NCELLS];
    int n = 0, cost = 0;
    for (int y = 0; y < NY; y++) {
        int dy = (y <= 11) ? 0 : 0;
        dy = (y < 11) ? (11 - y) : (y > 12 ? y - 12 : 0);
        for (int x = 0; x < NX; x++) {
            int dx = (x < 11) ? (11 - x) : (x > 12 ? x - 12 : 0);
            double rxy = hypot((double)x + 0.5 - 12.0, (double)y + 0.5 - 12.0);
            double l1 = (double)(dx + dy);
            double base_xy = (1.0 - g->l1_mix) * rxy + g->l1_mix * l1;
            int oid = orbit_id_table[x][y];
            double prev_p = -1e9;
            for (int z = 0; z < MAX_OPT_Z; z++) {
                uint8_t bt = grid[z][y][x];
                if (bt == 0) continue;
                cost += BLOCK_COST[bt];
                int dz = (z > 1) ? (z - 1) : 0;
                double p = base_xy + g->z_weight * dz + 0.4 * g->prio_adj[z][oid] + 0.001 * z;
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

static Genome make_seed(int mode) {
    Genome g;
    memset(&g, 0, sizeof(Genome));
    g.z_weight = 0.45;
    g.l1_mix = 0.5;

    for (int oid = 0; oid < NORBITS_XY; oid++) {
        int a = orbit_a[oid], b = orbit_b[oid];
        // Note: dx from core {11,12} is a (since a=0 means x in 11..12), wait:
        // In init_orbits: dx = 11-x (so x=11 -> dx=0, x=10 -> dx=1)!
        // So core face distance in xy is simply a + b!
        int l1_xy = a + b;
        double r = orbit_r[oid];

        if (mode == 0) {
            // Ultra-compact stone dome + z=0 stone diamond (Cost ~ 420)
            if (l1_xy <= 5) g.state[0][oid] = 2;
            if (r <= 2.7) g.state[1][oid] = 2;
            if (r <= 2.4) g.state[2][oid] = 2;
            if (r <= 1.9) g.state[3][oid] = 2;
            if (r <= 1.0) g.state[4][oid] = 2;
        } else if (mode == 1) {
            // 8 cardinal z=0 IRON blocks + compact stone dome + z=0 stone/firebreak-wood diamond (Cost ~ 480)
            if (l1_xy == 1) g.state[0][oid] = 3; // 8 cardinal iron blocks!
            else if (l1_xy <= 4) g.state[0][oid] = 2;
            else if (l1_xy <= 7) g.state[0][oid] = 6; // wood with cardinal stone firebreaks!
            if (r <= 2.7) g.state[1][oid] = 2;
            if (r <= 2.4) g.state[2][oid] = 2;
            if (r <= 1.9) g.state[3][oid] = 2;
            if (r <= 1.0) g.state[4][oid] = 2;
        } else if (mode == 2) {
            // 20 core-adjacent IRON blocks + ultra-tight stone/checker shell + z=0 diamond (Cost ~ 540)
            if (l1_xy == 1) { g.state[0][oid] = 3; g.state[1][oid] = 3; }
            if (l1_xy == 0) { g.state[2][oid] = 3; }
            for (int z = 0; z < 5; z++) {
                int dz = (z > 1) ? (z - 1) : 0;
                if (g.state[z][oid] == 0 && l1_xy + dz <= 2) g.state[z][oid] = 2;
            }
            if (g.state[0][oid] == 0 && l1_xy <= 5) g.state[0][oid] = 2;
        } else if (mode == 3) {
            // Our 11.25 circular stone fort [6.2, 3.2, 2.9, 2.6, 1.9]
            double rp[5] = {6.2, 3.2, 2.9, 2.6, 1.9};
            for (int z = 0; z < 5; z++) if (r <= rp[z]) g.state[z][oid] = 2;
        } else if (mode == 4) {
            // Stone crust + wood/checker interior + outer z=0 wood belt r=6.5..9.5 (boulder dead zone!)
            if (r <= 3.3) g.state[0][oid] = 2;
            else if (r >= 6.4 && r <= 9.6) g.state[0][oid] = 6; // firebreak wood in dead zone!
            if (r <= 2.3) g.state[1][oid] = 4; else if (r <= 3.2) g.state[1][oid] = 2;
            if (r <= 2.0) g.state[2][oid] = 4; else if (r <= 2.9) g.state[2][oid] = 2;
            if (r <= 2.4) g.state[3][oid] = 2;
            if (r <= 1.6) g.state[4][oid] = 2;
        } else if (mode == 5) {
            // Minimal cost (~310 coins) ultra-lean stone octahedron + wood/stone ram belt
            for (int z = 0; z < 4; z++) {
                int dz = (z > 1) ? (z - 1) : 0;
                if (l1_xy + dz <= 2) g.state[z][oid] = 2;
            }
            if (g.state[0][oid] == 0 && l1_xy <= 4) g.state[0][oid] = 2;
            else if (g.state[0][oid] == 0 && l1_xy <= 7) g.state[0][oid] = 4;
        }
    }
    return g;
}

int main(int argc, char **argv) {
    int total_sec = (argc > 1) ? atoi(argv[1]) : 45;
    init_orbits();

    SimBank *train_bank = create_bank(1000, 27182818ULL);
    SimBank *val_bank   = create_bank(3000, 20261219ULL);
    rng_seed(9988776655ULL);

    SimBank b120 = *train_bank; b120.num_sieges = 120;
    SimBank b400 = *train_bank; b400.num_sieges = 400;

    BlockSpec blocks[NCELLS];
    Genome best_g;
    double best_train = -1.0;

    printf("Evaluating 6 diverse architectural seeds:\n");
    Genome seeds[6];
    double seed_sc[6];
    for (int s = 0; s < 6; s++) {
        seeds[s] = make_seed(s);
        int cost = 0;
        int nb = decode_genome(&seeds[s], blocks, &cost);
        double tr = evaluate_fort(train_bank, blocks, nb, NULL);
        DiagStats vd;
        evaluate_fort_diag(val_bank, blocks, nb, NULL, &vd);
        seed_sc[s] = tr;
        printf("  Seed %d: cost=%3d blk=%3d | train1000=%.3f | val3000=%.3f +- %.3f | coinsL=%5.1f ramD=%4d bldD=%4d no$=%4d\n",
               s, cost, nb, tr, vd.mean_waves, vd.se_waves, vd.mean_coins_left, vd.ram_deaths, vd.boulder_deaths, vd.out_of_coins);
        if (tr > best_train) {
            best_train = tr;
            best_g = seeds[s];
            write_json("best_climb.json", blocks, nb);
        }
    }
    fflush(stdout);

    // Run multi-restart greedy randomized hill-climbing across top 3 seeds + best!
    // Identify active smart orbits: z=0 all 78 orbits; z=1..6 orbits with b <= 5 (21 orbits/layer)
    int active_z[256], active_oid[256], n_active = 0;
    for (int z = 0; z < MAX_OPT_Z; z++) {
        for (int oid = 0; oid < NORBITS_XY; oid++) {
            if (z == 0 || orbit_b[oid] <= 5) {
                active_z[n_active] = z;
                active_oid[n_active] = oid;
                n_active++;
            }
        }
    }

    time_t t0 = time(NULL);
    int evals = 0;
    // Climb from top seeds in round-robin bursts, then focus on overall champion!
    Genome walkers[3];
    double w_score[3];
    // Pick 3 best distinct seeds (say best, seed 1, seed 2)
    walkers[0] = best_g; w_score[0] = best_train;
    walkers[1] = seeds[1]; w_score[1] = seed_sc[1];
    walkers[2] = seeds[2]; w_score[2] = seed_sc[2];

    while (time(NULL) - t0 < total_sec) {
        double elapsed = (double)(time(NULL) - t0);
        int wi = (elapsed < total_sec * 0.45) ? (evals % 3) : 0;
        if (wi == 0) { walkers[0] = best_g; w_score[0] = best_train; }

        Genome cand = walkers[wi];
        int mtype = (int)(rng_next() % 100);
        if (mtype < 8) {
            double zw_opts[6] = {0.1, 0.25, 0.45, 0.75, 1.2, 2.0};
            double l1_opts[5] = {0.0, 0.25, 0.5, 0.75, 1.0};
            cand.z_weight = zw_opts[rng_next() % 6];
            cand.l1_mix   = l1_opts[rng_next() % 5];
        } else if (mtype < 22) {
            int k = (int)(rng_next() % n_active);
            cand.prio_adj[active_z[k]][active_oid[k]] = (int8_t)((int)(rng_next() % 9) - 4);
        } else {
            int nflips = (mtype < 72) ? 1 : 2;
            for (int f = 0; f < nflips; f++) {
                int k = (int)(rng_next() % n_active);
                int z = active_z[k], oid = active_oid[k];
                uint8_t st = (uint8_t)(rng_next() % NSTATES);
                // Restrict iron (3) to close to core (a+b <= 2 and z <= 2)
                if (st == 3 && (orbit_a[oid] + orbit_b[oid] > 2 || z > 2)) st = 2;
                cand.state[z][oid] = st;
            }
        }

        int ccost = 0;
        int cnb = decode_genome(&cand, blocks, &ccost);
        if (cnb <= 0 || ccost > 1000) continue;
        evals++;

        double target = w_score[wi];
        double s1 = evaluate_fort(&b120, blocks, cnb, NULL);
        if (s1 < target - 0.28) continue;
        double s2 = evaluate_fort(&b400, blocks, cnb, NULL);
        if (s2 < target - 0.10) continue;

        double sc = evaluate_fort(train_bank, blocks, cnb, NULL);
        if (sc > w_score[wi] + 1e-6) {
            walkers[wi] = cand;
            w_score[wi] = sc;
            if (sc > best_train + 1e-6) {
                best_train = sc;
                best_g = cand;
                DiagStats vd;
                evaluate_fort_diag(val_bank, blocks, cnb, NULL, &vd);
                printf("[%2lds ev=%5d w%d] NEW BEST train1000=%.3f | val3000=%.3f +- %.3f | cost=%3d blk=%3d | coinsL=%4.1f ramD=%4d bldD=%4d no$=%4d\n",
                       (long)(time(NULL) - t0), evals, wi, best_train,
                       vd.mean_waves, vd.se_waves, ccost, cnb,
                       vd.mean_coins_left, vd.ram_deaths, vd.boulder_deaths, vd.out_of_coins);
                fflush(stdout);
                if (validate_fort(blocks, cnb) == 0) write_json("best_climb.json", blocks, cnb);
            }
        }
    }

    // Final deterministic sweep over every active orbit on best_g!
    printf("Final systematic 1-orbit sweep...\n");
    for (int k = 0; k < n_active; k++) {
        int z = active_z[k], oid = active_oid[k];
        uint8_t orig = best_g.state[z][oid];
        for (uint8_t st = 0; st < NSTATES; st++) {
            if (st == orig) continue;
            if (st == 3 && (orbit_a[oid] + orbit_b[oid] > 2 || z > 2)) continue;
            Genome cand = best_g;
            cand.state[z][oid] = st;
            int ccost = 0;
            int cnb = decode_genome(&cand, blocks, &ccost);
            if (cnb <= 0 || ccost > 1000) continue;
            double s1 = evaluate_fort(&b120, blocks, cnb, NULL);
            if (s1 < best_train - 0.22) continue;
            double s2 = evaluate_fort(&b400, blocks, cnb, NULL);
            if (s2 < best_train - 0.08) continue;
            double sc = evaluate_fort(train_bank, blocks, cnb, NULL);
            if (sc > best_train + 0.002) {
                best_train = sc;
                best_g = cand;
                DiagStats vd;
                evaluate_fort_diag(val_bank, blocks, cnb, NULL, &vd);
                printf("[SWEEP z=%d oid=%d->%d] train1000=%.3f | val3000=%.3f +- %.3f | cost=%3d blk=%3d\n",
                       z, oid, st, best_train, vd.mean_waves, vd.se_waves, ccost, cnb);
                fflush(stdout);
                if (validate_fort(blocks, cnb) == 0) write_json("best_climb.json", blocks, cnb);
            }
        }
    }

    int fcost = 0;
    int fnb = decode_genome(&best_g, blocks, &fcost);
    DiagStats fd;
    evaluate_fort_diag(val_bank, blocks, fnb, NULL, &fd);
    printf("\nCHAMPION: train1000=%.3f | val3000=%.3f +- %.3f | cost=%d blk=%d valid=%d | coinsL=%.1f ramD=%d bldD=%d no$=%d\n",
           best_train, fd.mean_waves, fd.se_waves, fcost, fnb, validate_fort(blocks, fnb),
           fd.mean_coins_left, fd.ram_deaths, fd.boulder_deaths, fd.out_of_coins);
    if (validate_fort(blocks, fnb) == 0) write_json("best_climb.json", blocks, fnb);
    return 0;
}
