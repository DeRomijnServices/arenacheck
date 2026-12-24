#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "sim.c"

// Orbits: dx in 0..11, dy in 0..dx, z in 0..9
// dx = max(|x - 11|, |x - 12|) -> wait: for x in 0..23:
// d(x) = (x >= 12) ? (x - 12) : (11 - x), which is in 0..11!
// Let's check: x=11 -> 0, x=12 -> 0; x=10 -> 1, x=13 -> 1; x=9 -> 2, x=14 -> 2; x=8 -> 3, x=15 -> 3; x=0 -> 11, x=23 -> 11.

#define ND 12
#define NORB_XY 78  // ND*(ND+1)/2
#define NORBITS (NORB_XY * GZ)

// States:
// 0: empty
// 1: wood
// 2: stone
// 3: iron
// 4: checker3d wood/stone ((x+y+z)%2==0 ? wood : stone)
// 5: checker3d wood/empty ((x+y+z)%2==0 ? wood : empty)
// 6: firebreak 2w1s ((x+y+z)%3==0 ? stone : wood)
#define NSTATES 7

typedef struct {
    uint8_t state[NORBITS];
    int16_t prio[NORBITS]; // lower = repaired earlier!
} Genome;

static int orb_index(int dx, int dy, int z) {
    if (dy > dx) { int t = dx; dx = dy; dy = t; }
    int xy = (dx * (dx + 1)) / 2 + dy;
    return z * NORB_XY + xy;
}

static void cell_to_d(int x, int y, int *dx, int *dy) {
    int a = (x >= 12) ? (x - 12) : (11 - x);
    int b = (y >= 12) ? (y - 12) : (11 - y);
    if (a >= b) { *dx = a; *dy = b; }
    else { *dx = b; *dy = a; }
}

static int state_to_block(uint8_t st, int x, int y, int z) {
    switch (st) {
        case 0: return 0;
        case 1: return 1;
        case 2: return 2;
        case 3: return 3;
        case 4: return ((x + y + z) & 1) ? 2 : 1;
        case 5: return ((x + y + z) & 1) ? 0 : 1;
        case 6: return ((x + y + z) % 3 == 0) ? 2 : 1;
        default: return 0;
    }
}

typedef struct {
    int x, y, z, type;
    int key;
} SortBlock;

static int cmp_sblock(const void *a, const void *b) {
    const SortBlock *sa = (const SortBlock *)a;
    const SortBlock *sb = (const SortBlock *)b;
    if (sa->key != sb->key) return (sa->key > sb->key) - (sa->key < sb->key);
    if (sa->z != sb->z) return sa->z - sb->z;
    return 0;
}

// Decode genome into ordered block list. Enforces that within any (x, y) column,
// key(x, y, z) >= key(x, y, z-1) + 1 so bottom-to-top repair within every column is preserved!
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
                if (z == 0 && dx <= 2 && dy <= 2) continue; // 9..14 x 9..14
                int oid = orb_index(dx, dy, z);
                int bt = state_to_block(g->state[oid], x, y, z);
                if (bt > 0) {
                    int k = (int)g->prio[oid] * 16 + z;
                    if (k <= min_key) k = min_key + 1;
                    min_key = k;
                    sb[n].x = x;
                    sb[n].y = y;
                    sb[n].z = z;
                    sb[n].type = bt;
                    sb[n].key = k;
                    n++;
                }
            }
        }
    }

    qsort(sb, n, sizeof(SortBlock), cmp_sblock);
    for (int i = 0; i < n; i++) {
        xs[i] = sb[i].x;
        ys[i] = sb[i].y;
        zs[i] = sb[i].z;
        types[i] = sb[i].type;
    }
    return n;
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

static void init_default_prios(Genome *g) {
    for (int z = 0; z < GZ; z++) {
        for (int dx = 0; dx < ND; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                int oid = orb_index(dx, dy, z);
                // Default priority: inner core shield first, then inner ram ring, then outer rings, then high roofs
                int p = dx * 20 + dy * 5 + z * 8;
                if (dx <= 1 && z <= 3) p -= 100; // core cap & immediate collar highest priority!
                if (z == 0 && dx <= 5 && dy <= 2) p -= 30; // cardinal ram corridors high priority!
                g->prio[oid] = (int16_t)p;
            }
        }
    }
}

static void seed_design(Genome *g, int variant) {
    memset(g->state, 0, sizeof(g->state));
    init_default_prios(g);

    if (variant == 0) {
        // Seed 0: Cantilevered stone citadel (our 8.725 baseline, slightly trimmed)
        for (int dx = 3; dx <= 6; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                if (dy <= 3 || dx <= 4) g->state[orb_index(dx, dy, 0)] = 2;
            }
        }
        for (int dy = 0; dy <= 1; dy++) {
            g->state[orb_index(3, dy, 1)] = 2;
            g->state[orb_index(2, dy, 1)] = 2;
            g->state[orb_index(1, dy, 1)] = 2;
            g->state[orb_index(3, dy, 2)] = 2;
            g->state[orb_index(2, dy, 2)] = 2;
            g->state[orb_index(2, dy, 3)] = 2;
        }
        g->state[orb_index(1, 1, 1)] = 2;
        for (int z = 2; z <= 4; z++) {
            g->state[orb_index(0, 0, z)] = 2;
            g->state[orb_index(1, 0, z)] = 2;
            g->state[orb_index(1, 1, z)] = 2;
        }
    } else if (variant == 1) {
        // Seed 1: Core-Top Umbrella (NO z=1 bridge!) + Ground outer wall at dx=3
        for (int dx = 3; dx <= 7; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                if (dx == 3 && dy <= 2) {
                    for (int z = 0; z <= 4; z++) g->state[orb_index(dx, dy, z)] = 2;
                } else if (dy <= 2 && dx <= 6) {
                    g->state[orb_index(dx, dy, 0)] = 6; // firebreak wood/stone
                } else if (dx <= 5) {
                    g->state[orb_index(dx, dy, 0)] = 5; // checker wood/empty
                }
            }
        }
        // Core-top umbrella at z=2..4
        g->state[orb_index(0, 0, 2)] = 2;
        g->state[orb_index(1, 0, 2)] = 3; // iron overhang!
        g->state[orb_index(1, 1, 2)] = 2;
        g->state[orb_index(2, 0, 2)] = 2;
        for (int z = 3; z <= 4; z++) {
            g->state[orb_index(0, 0, z)] = 2;
            g->state[orb_index(1, 0, z)] = 2;
            g->state[orb_index(1, 1, z)] = 2;
        }
    } else {
        // Seed 2: Lean budget (~450 coins) cantilevered citadel with iron z=1 inner collar!
        for (int dx = 3; dx <= 8; dx++) {
            for (int dy = 0; dy <= 2; dy++) {
                g->state[orb_index(dx, dy, 0)] = (dx <= 4) ? 2 : 4;
            }
        }
        for (int dy = 0; dy <= 1; dy++) {
            g->state[orb_index(3, dy, 0)] = 2;
            g->state[orb_index(3, dy, 1)] = 2;
            g->state[orb_index(2, dy, 1)] = 2;
            g->state[orb_index(1, dy, 1)] = 2;
            g->state[orb_index(2, dy, 2)] = 2;
        }
        g->state[orb_index(1, 1, 1)] = 2;
        for (int z = 2; z <= 3; z++) {
            g->state[orb_index(0, 0, z)] = 2;
            g->state[orb_index(1, 0, z)] = 2;
            g->state[orb_index(1, 1, z)] = 2;
        }
    }
}

static void pick_active_orbit(RNG *rng, int *out_dx, int *out_dy, int *out_z) {
    double u = rng_uniform(rng);
    int dx, dy, z;
    if (u < 0.45) {
        // High-focus core/citadel zone: dx in 0..4, z in 1..6
        dx = (int)(rng_next(rng) % 5);
        dy = (int)(rng_next(rng) % (dx + 1));
        z = 1 + (int)(rng_next(rng) % 6);
    } else if (u < 0.85) {
        // Ground ram zone: dx in 3..10, dy in 0..dx, z = 0 (avoid dx=11 outer edge mostly)
        dx = 3 + (int)(rng_next(rng) % 8);
        dy = (int)(rng_next(rng) % (dx + 1));
        z = 0;
    } else {
        // Full valid space: dx in 0..11, z in 0..8
        dx = (int)(rng_next(rng) % 12);
        dy = (int)(rng_next(rng) % (dx + 1));
        z = (int)(rng_next(rng) % 9);
    }
    if (z <= 1 && dx == 0 && dy == 0) z = 2;
    if (z == 0 && dx <= 2 && dy <= 2) z = 1;
    *out_dx = dx; *out_dy = dy; *out_z = z;
}

int main(int argc, char **argv) {
    double max_seconds = (argc > 1) ? atof(argv[1]) : 45.0;
    int start_variant = (argc > 2) ? atoi(argv[2]) : -1;
    const char *out_file = (argc > 3) ? argv[3] : "best_opt.json";
    int seed_off = (argc > 4) ? atoi(argv[4]) : 0;

    struct timespec t_start, t_now;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    RNG rng;
    rng_seed(&rng, 20261221ULL + (uint64_t)(start_variant + 10 + seed_off * 17) * 99991ULL);

    int xs[NCELLS], ys[NCELLS], zs[NCELLS], types[NCELLS];

    Genome global_best;
    double global_best_train = -1.0;
    double global_best_val = -1.0;

    int v_lo = (start_variant >= 0) ? start_variant : 0;
    int v_hi = (start_variant >= 0) ? start_variant : 2;

    for (int v = v_lo; v <= v_hi; v++) {
        Genome cur;
        seed_design(&cur, v);
        int nb = decode_genome(&cur, xs, ys, zs, types);
        int cost = 0;
        int err = validate_fort(nb, xs, ys, zs, types, &cost);
        if (err != 0) {
            printf("Seed %d invalid: err=%d cost=%d\n", v, err, cost);
            continue;
        }
        double cur_fast = simulate_fort(nb, xs, ys, zs, types, 120, 10000ULL, NULL, NULL);
        double cur_train = simulate_fort(nb, xs, ys, zs, types, 500, 50000ULL, NULL, NULL);
        printf("[Seed %d] init cost=%d n=%d fast=%.3f train=%.3f\n", v, cost, nb, cur_fast, cur_train);
        fflush(stdout);

        if (cur_train > global_best_train) {
            global_best = cur;
            global_best_train = cur_train;
            global_best_val = simulate_fort(nb, xs, ys, zs, types, 2000, 900000ULL, NULL, NULL);
            write_json(out_file, nb, xs, ys, zs, types);
            printf("  -> GLOBAL BEST val=%.3f (train=%.3f, cost=%d)\n", global_best_val, global_best_train, cost);
            fflush(stdout);
        }

        double seg_sec = max_seconds / (double)(v_hi - v_lo + 1);
        struct timespec seg_start;
        clock_gettime(CLOCK_MONOTONIC, &seg_start);

        int iters = 0, valid_tries = 0, accepts = 0;
        while (1) {
            if ((iters & 63) == 0) {
                clock_gettime(CLOCK_MONOTONIC, &t_now);
                double el = (t_now.tv_sec - seg_start.tv_sec) + 1e-9 * (t_now.tv_nsec - seg_start.tv_nsec);
                if (el >= seg_sec) break;
            }
            iters++;

            clock_gettime(CLOCK_MONOTONIC, &t_now);
            double el = (t_now.tv_sec - seg_start.tv_sec) + 1e-9 * (t_now.tv_nsec - seg_start.tv_nsec);
            double frac = el / seg_sec;
            double temp = 0.25 * pow(0.02, frac); // cools from 0.25 down to 0.005 waves

            Genome cand = cur;
            double rmove = rng_uniform(&rng);
            if (rmove < 0.50) {
                // Single orbit state mutation
                int dx, dy, z;
                pick_active_orbit(&rng, &dx, &dy, &z);
                int oid = orb_index(dx, dy, z);
                uint8_t ns = (uint8_t)(rng_next(&rng) % NSTATES);
                if (ns == cand.state[oid]) ns = (ns + 1) % NSTATES;
                cand.state[oid] = ns;
            } else if (rmove < 0.78) {
                // Double orbit mutation (allows trading cost or bridging support!)
                for (int m = 0; m < 2; m++) {
                    int dx, dy, z;
                    pick_active_orbit(&rng, &dx, &dy, &z);
                    int oid = orb_index(dx, dy, z);
                    cand.state[oid] = (uint8_t)(rng_next(&rng) % NSTATES);
                }
            } else if (rmove < 0.90) {
                // Triple mutation (e.g. building or removing a bridge/column)
                int dx = (int)(rng_next(&rng) % 5);
                int dy = (int)(rng_next(&rng) % (dx + 1));
                uint8_t st = (uint8_t)(rng_next(&rng) % NSTATES);
                int z0 = (dx == 0 && dy == 0) ? 2 : ((dx <= 2 && dy <= 2) ? 1 : 0);
                int z1 = z0 + 1 + (int)(rng_next(&rng) % 3);
                if (z1 >= GZ) z1 = GZ - 1;
                for (int z = z0; z <= z1; z++) cand.state[orb_index(dx, dy, z)] = st;
            } else {
                // Repair priority mutation!
                for (int m = 0; m < 2; m++) {
                    int dx, dy, z;
                    pick_active_orbit(&rng, &dx, &dy, &z);
                    int oid = orb_index(dx, dy, z);
                    int delta = (int)(rng_next(&rng) % 161) - 80;
                    int np = (int)cand.prio[oid] + delta;
                    if (np < -500) np = -500;
                    if (np > 500) np = 500;
                    cand.prio[oid] = (int16_t)np;
                }
            }

            int c_nb = decode_genome(&cand, xs, ys, zs, types);
            int c_cost = 0;
            if (validate_fort(c_nb, xs, ys, zs, types, &c_cost) != 0) continue;
            valid_tries++;

            // Stage 1: fast 120-siege filter
            double c_fast = simulate_fort(c_nb, xs, ys, zs, types, 120, 10000ULL, NULL, NULL);
            if (c_fast < cur_fast - 0.35 - 2.0 * temp) continue;

            // Stage 2: 500-siege evaluation
            double c_train = simulate_fort(c_nb, xs, ys, zs, types, 500, 50000ULL, NULL, NULL);
            double diff = c_train - cur_train;
            if (diff >= 0.0 || rng_uniform(&rng) < exp(diff / temp)) {
                cur = cand;
                cur_fast = c_fast;
                cur_train = c_train;
                accepts++;

                if (c_train > global_best_train) {
                    global_best = cand;
                    global_best_train = c_train;
                    int ram_d = 0;
                    global_best_val = simulate_fort(c_nb, xs, ys, zs, types, 2000, 900000ULL, NULL, &ram_d);
                    write_json(out_file, c_nb, xs, ys, zs, types);
                    printf("  [v=%d it=%d] NEW BEST train=%.3f | val2000=%.3f (ram_d=%d/2000) | cost=%d (rep=%d) n=%d\n",
                           v, iters, global_best_train, global_best_val, ram_d, c_cost, 1000 - c_cost, c_nb);
                    fflush(stdout);
                }
            }
        }
        printf("[Seed %d done] iters=%d valid=%d accepts=%d final_train=%.3f\n", v, iters, valid_tries, accepts, cur_train);
        fflush(stdout);
    }

    printf("\nFINAL GLOBAL BEST: train=%.3f, val2000=%.3f\n", global_best_train, global_best_val);
    return 0;
}
