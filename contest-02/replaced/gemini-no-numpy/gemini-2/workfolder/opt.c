#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>

/* Include simulator directly for zero-overhead inline calls */
#include "sim.c"

typedef struct {
    uint8_t g[NX][NY][NZ];
} GridFort;

static int grid_cost(const GridFort *f) {
    int c = 0;
    for (int x = 0; x < NX; x++)
        for (int y = 0; y < NY; y++)
            for (int z = 0; z < NZ; z++)
                c += BLK_COST[f->g[x][y][z]];
    return c;
}

static void prune_grid_inplace(GridFort *f) {
    uint8_t tg[NCELLS];
    int16_t hg[NCELLS];
    memset(tg, 0, sizeof(tg));
    memset(hg, 0, sizeof(hg));

    for (int x = 0; x < NX; x++) {
        for (int y = 0; y < NY; y++) {
            for (int z = 0; z < NZ; z++) {
                uint8_t t = f->g[x][y][z];
                if (t == 0) continue;
                if (is_core(x, y, z) || is_forbidden_ground(x, y, z)) {
                    f->g[x][y][z] = 0;
                    continue;
                }
                int idx = cell_idx(x, y, z);
                tg[idx] = t;
                hg[idx] = (int16_t)BLK_HP[t];
            }
        }
    }
    enforce_support(tg, hg, 1);
    for (int x = 0; x < NX; x++)
        for (int y = 0; y < NY; y++)
            for (int z = 0; z < NZ; z++)
                f->g[x][y][z] = tg[cell_idx(x, y, z)];
}

typedef struct {
    BlockSpec b;
    int key;
} KeyedBlock;

static int cmp_keyed(const void *a, const void *b) {
    const KeyedBlock *ka = (const KeyedBlock *)a;
    const KeyedBlock *kb = (const KeyedBlock *)b;
    return (ka->key > kb->key) - (ka->key < kb->key);
}

/* Convert GridFort to topologically valid repair-prioritized BlockSpec list.
   prio_mode = 0: standard z-first then radial distance
   prio_mode = 1: column-priority (core roof & inner shell first, then inner ram throat, then outer) */
static int grid_to_blocks(const GridFort *f, BlockSpec *out, int prio_mode) {
    KeyedBlock kb[1024];
    int n = 0;

    for (int x = 0; x < NX; x++) {
        for (int y = 0; y < NY; y++) {
            int prev_key = -1;
            double dx = (x + 0.5) - 12.0;
            double dy = (y + 0.5) - 12.0;
            double r = sqrt(dx * dx + dy * dy);
            int r_int = (int)(r * 100.0);

            for (int z = 0; z < NZ; z++) {
                uint8_t t = f->g[x][y][z];
                if (t == 0) continue;
                if (n >= 1024) return -1;

                int raw_key;
                if (prio_mode == 0) {
                    raw_key = z * 100000 + r_int * 10;
                } else {
                    int tier;
                    if ((x == 11 || x == 12) && (y == 11 || y == 12) && z <= 4) {
                        tier = 0; // direct core roof
                    } else if (x >= 10 && x <= 13 && y >= 10 && y <= 13 && z <= 3) {
                        tier = 1; // tight inner core shell
                    } else if (z == 0 && r <= 5.8) {
                        tier = 2; // inner ram throat + support bases
                    } else if (x >= 8 && x <= 15 && y >= 8 && y <= 15 && z <= 3) {
                        tier = 3; // mid dome & support pillars
                    } else if (z == 0 && r <= 8.5) {
                        tier = 4; // mid ram shield
                    } else if (z >= 4) {
                        tier = 5; // high dome cap
                    } else {
                        tier = 6; // outer ram perimeter
                    }
                    raw_key = tier * 100000 + z * 5000 + r_int;
                }

                if (prev_key >= 0 && raw_key <= prev_key) {
                    raw_key = prev_key + 1;
                }
                prev_key = raw_key;

                kb[n].b.x = x;
                kb[n].b.y = y;
                kb[n].b.z = z;
                kb[n].b.type = t;
                kb[n].key = raw_key;
                n++;
            }
        }
    }

    qsort(kb, (size_t)n, sizeof(KeyedBlock), cmp_keyed);
    for (int i = 0; i < n; i++) out[i] = kb[i].b;
    return n;
}

static void set_d4(GridFort *f, int dx, int dy, int z, uint8_t t) {
    // dx, dy in 0..11 corresponds to offset from 12..23 and 11..0
    int xs[2] = {12 + dx, 11 - dx};
    int ys[2] = {12 + dy, 11 - dy};
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            int x1 = xs[i], y1 = ys[j];
            if (!is_core(x1, y1, z) && !is_forbidden_ground(x1, y1, z))
                f->g[x1][y1][z] = t;
            int x2 = ys[j], y2 = xs[i];
            if (!is_core(x2, y2, z) && !is_forbidden_ground(x2, y2, z))
                f->g[x2][y2][z] = t;
        }
    }
}

static void set_c4(GridFort *f, int x, int y, int z, uint8_t t) {
    int cx = x, cy = y;
    for (int rot = 0; rot < 4; rot++) {
        if (!is_core(cx, cy, z) && !is_forbidden_ground(cx, cy, z))
            f->g[cx][cy][z] = t;
        int nx = 23 - cy;
        int ny = cx;
        cx = nx;
        cy = ny;
    }
}

typedef struct {
    int dx, dy, z;
} OrbitD4;

static int build_d4_orbits(OrbitD4 *orbs) {
    int n = 0;
    for (int dx = 0; dx < 12; dx++) {
        for (int dy = 0; dy <= dx; dy++) {
            for (int z = 0; z < 8; z++) {
                int x = 12 + dx, y = 12 + dy;
                if (is_core(x, y, z) || is_forbidden_ground(x, y, z)) continue;
                // Restrict z >= 1 to dx <= 5 (x in 6..17) since boulders near core never need walls at x < 6
                if (z >= 1 && dx > 5) continue;
                // Restrict z >= 4 to dx <= 3
                if (z >= 4 && dx > 3) continue;
                orbs[n].dx = dx;
                orbs[n].dy = dy;
                orbs[n].z = z;
                n++;
            }
        }
    }
    return n;
}

static double eval_grid(const GridFort *f, int n_sieges, int prio_mode) {
    if (grid_cost(f) > 1000) return -1.0;
    BlockSpec blks[1024];
    int nb = grid_to_blocks(f, blks, prio_mode);
    if (nb < 0) return -1.0;
    return eval_fort_bank(blks, nb, n_sieges, NULL);
}

/* Quick 2-stage evaluation: fast screen on 120 sieges, full eval on n_full if competitive */
static double eval_grid_fast(const GridFort *f, int n_full, int prio_mode, double cutoff) {
    if (grid_cost(f) > 1000) return -1.0;
    BlockSpec blks[1024];
    int nb = grid_to_blocks(f, blks, prio_mode);
    if (nb < 0) return -1.0;
    double s1 = eval_fort_bank(blks, nb, 120, NULL);
    if (s1 < cutoff - 0.25) return s1;
    return eval_fort_bank(blks, nb, n_full, NULL);
}

static void make_seed_fort(GridFort *f, int seed_kind) {
    memset(f, 0, sizeof(*f));
    if (seed_kind == 0) {
        // Seed 0: Cantilever stone dome + stone/wood ram disk (around ~8.9 waves)
        for (int dx = 0; dx < 12; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                double r = hypot(dx + 0.5, dy + 0.5);
                if (r <= 10.5 && !(dx <= 2 && dy <= 2)) {
                    set_d4(f, dx, dy, 0, (r <= 5.5) ? BLK_STONE : BLK_WOOD);
                }
            }
        }
        for (int dy = 0; dy <= 1; dy++) {
            set_d4(f, 3, dy, 0, BLK_STONE);
            set_d4(f, 3, dy, 1, BLK_STONE);
            set_d4(f, 3, dy, 2, BLK_STONE);
            set_d4(f, 2, dy, 1, BLK_STONE);
            set_d4(f, 1, dy, 1, BLK_STONE);
        }
        set_d4(f, 1, 1, 1, BLK_STONE);
        for (int z = 2; z <= 5; z++) set_d4(f, 0, 0, z, BLK_STONE);
        for (int z = 2; z <= 4; z++) { set_d4(f, 1, 0, z, BLK_STONE); set_d4(f, 1, 1, z, BLK_STONE); }
        set_d4(f, 2, 0, 2, BLK_STONE);
        set_d4(f, 2, 1, 2, BLK_STONE);
    } else if (seed_kind == 1) {
        // Seed 1: High-reserve compact 100% repairable mushroom + tight ram throat
        for (int dx = 0; dx < 12; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                double r = hypot(dx + 0.5, dy + 0.5);
                if (r <= 7.5 && !(dx <= 2 && dy <= 2)) {
                    set_d4(f, dx, dy, 0, (r <= 4.8) ? BLK_STONE : BLK_WOOD);
                }
            }
        }
        for (int dy = 0; dy <= 2; dy++) {
            set_d4(f, 3, dy, 0, BLK_STONE);
            set_d4(f, 3, dy, 1, BLK_STONE);
            set_d4(f, 3, dy, 2, BLK_STONE);
        }
        for (int z = 2; z <= 4; z++) set_d4(f, 0, 0, z, BLK_STONE);
        for (int z = 2; z <= 3; z++) { set_d4(f, 1, 0, z, BLK_STONE); set_d4(f, 1, 1, z, BLK_STONE); }
    } else if (seed_kind == 2) {
        // Seed 2: Wood-interior stone-skin dome + tight stone/iron ram throat
        for (int dx = 0; dx < 12; dx++) {
            for (int dy = 0; dy <= dx; dy++) {
                double r = hypot(dx + 0.5, dy + 0.5);
                if (r <= 8.5 && !(dx <= 2 && dy <= 2)) {
                    set_d4(f, dx, dy, 0, (r <= 5.5) ? BLK_STONE : BLK_WOOD);
                }
            }
        }
        for (int dy = 0; dy <= 1; dy++) {
            set_d4(f, 3, dy, 0, BLK_STONE);
            set_d4(f, 3, dy, 1, BLK_STONE);
            set_d4(f, 2, dy, 1, BLK_IRON);
            set_d4(f, 1, dy, 1, BLK_IRON);
        }
        set_d4(f, 0, 0, 2, BLK_WOOD);
        set_d4(f, 0, 0, 3, BLK_WOOD);
        set_d4(f, 0, 0, 4, BLK_STONE);
        set_d4(f, 1, 0, 2, BLK_STONE);
        set_d4(f, 1, 0, 3, BLK_STONE);
        set_d4(f, 1, 1, 2, BLK_STONE);
    }
    prune_grid_inplace(f);
}

static void write_fort_json(const GridFort *f, int prio_mode, const char *filename) {
    BlockSpec blks[1024];
    int nb = grid_to_blocks(f, blks, prio_mode);
    const char *tnames[4] = {"empty", "wood", "stone", "iron"};
    FILE *fp = fopen(filename, "w");
    fprintf(fp, "{\"blocks\": [");
    for (int i = 0; i < nb; i++) {
        fprintf(fp, "%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",
                (i == 0) ? "" : ", ", blks[i].x, blks[i].y, blks[i].z, tnames[blks[i].type]);
    }
    fprintf(fp, "]}\n");
    fclose(fp);
}

int main(int argc, char **argv) {
    int n_train = (argc > 1) ? atoi(argv[1]) : 800;
    int sa_iters = (argc > 2) ? atoi(argv[2]) : 12000;

    double t_start = (double)clock() / CLOCKS_PER_SEC;
    init_bank(n_train, 20261222ULL);
    printf("Initialized %d train sieges in %.2fs\n", n_train, (double)clock()/CLOCKS_PER_SEC - t_start);

    OrbitD4 orbs[512];
    int n_orbs = build_d4_orbits(orbs);
    printf("D4 active orbits: %d\n", n_orbs);

    GridFort global_best;
    double global_best_sc = -1.0;
    int global_best_prio = 1;

    Rng opt_rng;
    rng_seed(&opt_rng, 7777777ULL);

    for (int sk = 0; sk < 3; sk += 2) {
        GridFort cur, best;
        make_seed_fort(&cur, sk);
        int prio = 1;
        double sc0 = eval_grid(&cur, n_train, 0);
        double sc1 = eval_grid(&cur, n_train, 1);
        double cur_sc = (sc1 >= sc0) ? sc1 : sc0;
        prio = (sc1 >= sc0) ? 1 : 0;
        best = cur;
        double best_sc = cur_sc;
        printf("\n--- Seed %d initial: prio0=%.3f prio1=%.3f cost=%d ---\n", sk, sc0, sc1, grid_cost(&cur));
        fflush(stdout);

        // First: fast greedy D4 coordinate ascent to reach local peak immediately!
        for (int pass = 0; pass < 4; pass++) {
            int imp0 = 0;
            for (int oi = 0; oi < n_orbs; oi++) {
                int x = 12 + orbs[oi].dx, y = 12 + orbs[oi].dy, z = orbs[oi].z;
                uint8_t orig = best.g[x][y][z];
                for (uint8_t nt = 0; nt <= 3; nt++) {
                    if (nt == orig) continue;
                    GridFort cand = best;
                    set_d4(&cand, orbs[oi].dx, orbs[oi].dy, z, nt);
                    prune_grid_inplace(&cand);
                    if (grid_cost(&cand) > 1000) continue;
                    double sc = eval_grid_fast(&cand, n_train, prio, best_sc);
                    if (sc > best_sc + 1e-6) {
                        double exact = eval_grid(&cand, n_train, prio);
                        if (exact > best_sc + 1e-6) {
                            best = cand;
                            best_sc = exact;
                            orig = best.g[x][y][z];
                            imp0 = 1;
                        }
                    }
                }
            }
            printf("  [Seed %d pass %d] %.4f (cost=%d, res=%d)\n", sk, pass, best_sc, grid_cost(&best), 1000 - grid_cost(&best));
            fflush(stdout);
            if (best_sc > global_best_sc) {
                global_best_sc = best_sc;
                global_best = best;
                global_best_prio = prio;
                write_fort_json(&global_best, global_best_prio, "cand_live.json");
            }
            if (!imp0) break;
        }
        cur = best;
        cur_sc = best_sc;

        for (int it = 0; it < sa_iters; it++) {
            if (it > 0 && it % 200 == 0) {
                cur = best;
                cur_sc = best_sc;
            }
            double prog = (double)it / (double)sa_iters;
            double temp = 0.015 * pow(0.08, prog);

            GridFort cand = cur;
            uint64_t r = rng_u64(&opt_rng) % 100;

            if (r < 60) {
                // Single orbit mutation
                int oi = (int)(rng_u64(&opt_rng) % (uint64_t)n_orbs);
                uint8_t nt = (uint8_t)(rng_u64(&opt_rng) & 3ULL);
                set_d4(&cand, orbs[oi].dx, orbs[oi].dy, orbs[oi].z, nt);
            } else if (r < 85) {
                // Two-orbit swap/simultaneous mutation
                int o1 = (int)(rng_u64(&opt_rng) % (uint64_t)n_orbs);
                int o2 = (int)(rng_u64(&opt_rng) % (uint64_t)n_orbs);
                uint8_t nt1 = (uint8_t)(rng_u64(&opt_rng) & 3ULL);
                uint8_t nt2 = (uint8_t)(rng_u64(&opt_rng) & 3ULL);
                set_d4(&cand, orbs[o1].dx, orbs[o1].dy, orbs[o1].z, nt1);
                set_d4(&cand, orbs[o2].dx, orbs[o2].dy, orbs[o2].z, nt2);
            } else {
                // Column / cantilever bridge macro-move
                int dx = (int)(rng_u64(&opt_rng) % 5);
                int dy = (int)(rng_u64(&opt_rng) % (uint64_t)(dx + 1));
                int h = (int)(rng_u64(&opt_rng) % 7);
                uint8_t t = (uint8_t)(1 + (rng_u64(&opt_rng) % 3));
                if (dx <= 2 && dy <= 2 && h >= 1) {
                    // Ensure support bridge from dx=3 if needed
                    if (dy <= 2) {
                        set_d4(&cand, 3, dy, 0, BLK_STONE);
                        set_d4(&cand, 3, dy, 1, BLK_STONE);
                        set_d4(&cand, 2, dy, 1, t);
                    }
                }
                for (int z = 0; z < 8; z++) {
                    set_d4(&cand, dx, dy, z, (z <= h) ? t : BLK_EMPTY);
                }
            }

            prune_grid_inplace(&cand);
            if (grid_cost(&cand) > 1000) continue;

            double cutoff = cur_sc - temp * 3.0;
            double cand_sc = eval_grid_fast(&cand, n_train, prio, cutoff);
            if (cand_sc < 0) continue;

            double diff = cand_sc - cur_sc;
            if (diff >= 0.0 || rng_uniform01(&opt_rng) < exp(diff / temp)) {
                cur = cand;
                cur_sc = cand_sc;
                if (cand_sc > best_sc) {
                    // Re-verify full n_train (already full if >= cutoff-0.35, ensure exact)
                    double exact = eval_grid(&cand, n_train, prio);
                    if (exact > best_sc) {
                        best_sc = exact;
                        cur_sc = exact;
                        best = cand;
                        printf("  [Seed %d it %5d] NEW BEST %.4f (cost=%d, res=%d)\n",
                               sk, it, best_sc, grid_cost(&best), 1000 - grid_cost(&best));
                        fflush(stdout);
                        if (best_sc > global_best_sc) {
                            global_best_sc = best_sc;
                            global_best = best;
                            global_best_prio = prio;
                            write_fort_json(&global_best, global_best_prio, "cand_live.json");
                        }
                    }
                }
            }
        }

        // Coordinate ascent polish on best of this seed
        int improved = 1;
        while (improved) {
            improved = 0;
            for (int oi = 0; oi < n_orbs; oi++) {
                int x = 12 + orbs[oi].dx, y = 12 + orbs[oi].dy, z = orbs[oi].z;
                uint8_t orig = best.g[x][y][z];
                for (uint8_t nt = 0; nt <= 3; nt++) {
                    if (nt == orig) continue;
                    GridFort cand = best;
                    set_d4(&cand, orbs[oi].dx, orbs[oi].dy, z, nt);
                    prune_grid_inplace(&cand);
                    if (grid_cost(&cand) > 1000) continue;
                    double sc = eval_grid_fast(&cand, n_train, prio, best_sc);
                    if (sc > best_sc + 1e-6) {
                        double exact = eval_grid(&cand, n_train, prio);
                        if (exact > best_sc + 1e-6) {
                            best = cand;
                            best_sc = exact;
                            orig = best.g[x][y][z];
                            improved = 1;
                            printf("  [D4 Polish] %.4f (cost=%d, res=%d)\n", best_sc, grid_cost(&best), 1000 - grid_cost(&best));
                            fflush(stdout);
                        }
                    }
                }
            }
        }

        if (best_sc > global_best_sc) {
            global_best_sc = best_sc;
            global_best = best;
            global_best_prio = prio;
        }
    }

    // C4 (4-fold rotational symmetry) fine-grained polish on global_best!
    printf("\n--- Starting C4 (4-fold rotational) fine polish from %.4f ---\n", global_best_sc);
    int c4_imp = 1;
    for (int c4p = 0; c4p < 2 && c4_imp; c4p++) {
        c4_imp = 0;
        for (int x = 12; x < 21; x++) {
            for (int y = 12; y < 21; y++) {
                for (int z = 0; z < 7; z++) {
                    if (z >= 1 && (x > 16 || y > 16)) continue;
                    if (z >= 4 && (x > 15 || y > 15)) continue;
                    if (is_core(x, y, z) || is_forbidden_ground(x, y, z)) continue;
                    uint8_t orig = global_best.g[x][y][z];
                    for (uint8_t nt = 0; nt <= 3; nt++) {
                        if (nt == orig) continue;
                        GridFort cand = global_best;
                        set_c4(&cand, x, y, z, nt);
                        prune_grid_inplace(&cand);
                        if (grid_cost(&cand) > 1000) continue;
                        double sc = eval_grid_fast(&cand, n_train, global_best_prio, global_best_sc);
                        if (sc > global_best_sc + 1e-6) {
                            double exact = eval_grid(&cand, n_train, global_best_prio);
                            if (exact > global_best_sc + 1e-6) {
                                global_best = cand;
                                global_best_sc = exact;
                                orig = global_best.g[x][y][z];
                                c4_imp = 1;
                                write_fort_json(&global_best, global_best_prio, "cand_live.json");
                                printf("  [C4 Polish] %.4f (cost=%d, res=%d)\n",
                                       global_best_sc, grid_cost(&global_best), 1000 - grid_cost(&global_best));
                                fflush(stdout);
                            }
                        }
                    }
                }
            }
        }
    }

    // Check prio_mode 0 vs 1 on global_best
    double p0 = eval_grid(&global_best, n_train, 0);
    double p1 = eval_grid(&global_best, n_train, 1);
    global_best_prio = (p1 >= p0) ? 1 : 0;
    printf("Train prio0=%.4f prio1=%.4f -> picked prio=%d\n", p0, p1, global_best_prio);

    write_fort_json(&global_best, global_best_prio, "cand_opt1.json");

    // Independent 3000-siege validation!
    init_bank(3000, 88888888ULL);
    double val_opt = eval_grid(&global_best, 3000, global_best_prio);
    GridFort base0;
    make_seed_fort(&base0, 0);
    double val_base = eval_grid(&base0, 3000, 0);
    printf("\n=== VALIDATION (3000 unseen sieges) ===\n");
    printf("Seed0 baseline: %.4f (cost=%d)\n", val_base, grid_cost(&base0));
    printf("Optimized fort: %.4f (cost=%d, reserve=%d)\n", val_opt, grid_cost(&global_best), 1000 - grid_cost(&global_best));
    return 0;
}
