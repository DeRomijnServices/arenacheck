#include "sim.c"
#include <time.h>

// Orbits: (u, v, z, parity) where u in 0..11 (dist from 12: x in {11-u, 12+u}),
// v in 0..u (dist from 12: y in {11-v, 12+v}), plus swap(u,v), z in 0..7, parity = (x+y)&1 in 0..1.
#define MAX_Z_OPT 7
#define MAX_ORBITS 1200

typedef struct {
    int u, v, z, par;
    int ncells;
    int xs[4], ys[4], zs[4];
} orbit_t;

static orbit_t g_orbits[MAX_ORBITS];
static int g_norbits = 0;
static int g_cell_to_orbit[NCELLS];

static void build_orbits(void) {
    for (int c = 0; c < NCELLS; c++) g_cell_to_orbit[c] = -1;
    g_norbits = 0;
    for (int z = 0; z < MAX_Z_OPT; z++) {
        for (int u = 0; u < 12; u++) {
            for (int v = 0; v <= u; v++) {
                // Skip core
                if (u == 0 && v == 0 && z <= 1) continue;
                // Skip forbidden ground
                if (z == 0 && u <= 2 && v <= 2) continue;
                // Prune useless high-altitude outer cells: for u >= 5, z >= 2 is useless
                if (u >= 5 && z >= 2) continue;
                if (u >= 7 && z >= 1) continue;

                for (int par = 0; par < 2; par++) {
                    orbit_t orb;
                    orb.u = u; orb.v = v; orb.z = z; orb.par = par;
                    orb.ncells = 0;

                    int cand_x[8] = {11 - u, 12 + u, 11 - u, 12 + u, 11 - v, 12 + v, 11 - v, 12 + v};
                    int cand_y[8] = {11 - v, 11 - v, 12 + v, 12 + v, 11 - u, 11 - u, 12 + u, 12 + u};
                    for (int k = 0; k < 8; k++) {
                        int x = cand_x[k], y = cand_y[k];
                        if (((x + y) & 1) != par) continue;
                        int dup = 0;
                        for (int j = 0; j < orb.ncells; j++) {
                            if (orb.xs[j] == x && orb.ys[j] == y) { dup = 1; break; }
                        }
                        if (!dup) {
                            orb.xs[orb.ncells] = x;
                            orb.ys[orb.ncells] = y;
                            orb.zs[orb.ncells] = z;
                            orb.ncells++;
                        }
                    }
                    if (orb.ncells > 0) {
                        int oid = g_norbits++;
                        g_orbits[oid] = orb;
                        for (int j = 0; j < orb.ncells; j++) {
                            g_cell_to_orbit[cell_idx(orb.xs[j], orb.ys[j], z)] = oid;
                        }
                    }
                }
            }
        }
    }
}

typedef struct {
    uint8_t mat[MAX_ORBITS];  // 0=empty, 1=wood, 2=stone, 3=iron
    uint8_t prio[MAX_ORBITS]; // 0..7 repair priority
} genome_t;

typedef struct {
    int x, y, z, t, key;
} blk_item_t;

static int cmp_blk_item(const void *a, const void *b) {
    const blk_item_t *ba = (const blk_item_t *)a;
    const blk_item_t *bb = (const blk_item_t *)b;
    if (ba->key != bb->key) return ba->key - bb->key;
    if (ba->z != bb->z) return ba->z - bb->z;
    if (ba->x != bb->x) return ba->x - bb->x;
    return ba->y - bb->y;
}

static int decode_genome(const genome_t *g, int *xs, int *ys, int *zs, int *ts, int *out_cost) {
    int grid_mat[GX][GY][MAX_Z_OPT];
    int grid_prio[GX][GY][MAX_Z_OPT];
    memset(grid_mat, 0, sizeof(grid_mat));
    memset(grid_prio, 0, sizeof(grid_prio));

    int cost = 0;
    int count = 0;
    for (int i = 0; i < g_norbits; i++) {
        int m = g->mat[i];
        if (m == 0) continue;
        const orbit_t *o = &g_orbits[i];
        cost += TYPE_COST[m] * o->ncells;
        count += o->ncells;
        for (int j = 0; j < o->ncells; j++) {
            grid_mat[o->xs[j]][o->ys[j]][o->z] = m;
            grid_prio[o->xs[j]][o->ys[j]][o->z] = g->prio[i];
        }
    }
    if (out_cost) *out_cost = cost;
    if (cost > 1000 || count > 1000) return -1;

    blk_item_t items[MAX_BLOCKS];
    int n = 0;
    for (int x = 0; x < GX; x++) {
        for (int y = 0; y < GY; y++) {
            int prev_key = -1;
            for (int z = 0; z < MAX_Z_OPT; z++) {
                int m = grid_mat[x][y][z];
                if (!m) continue;
                int raw = grid_prio[x][y][z] * 16 + z;
                int key = (prev_key + 1 > raw) ? (prev_key + 1) : raw;
                prev_key = key;
                items[n].x = x;
                items[n].y = y;
                items[n].z = z;
                items[n].t = m;
                items[n].key = key;
                n++;
            }
        }
    }
    qsort(items, (size_t)n, sizeof(blk_item_t), cmp_blk_item);
    for (int i = 0; i < n; i++) {
        xs[i] = items[i].x;
        ys[i] = items[i].y;
        zs[i] = items[i].z;
        ts[i] = items[i].t;
    }
    return n;
}

static double eval_genome(const genome_t *g, int siege_offset, int num_eval, int *out_cost) {
    int xs[MAX_BLOCKS], ys[MAX_BLOCKS], zs[MAX_BLOCKS], ts[MAX_BLOCKS];
    int n = decode_genome(g, xs, ys, zs, ts, out_cost);
    if (n < 0) return -1.0;
    fort_compiled_t fc;
    if (compile_fort(n, xs, ys, zs, ts, &fc) != 0) return -1.0;
    long total = 0;
    for (int s = 0; s < num_eval; s++) {
        total += run_one_siege(&fc, &g_sieges[siege_offset + s]);
    }
    return (double)total / (double)num_eval;
}

static void save_genome_json(const genome_t *g, const char *path) {
    int xs[MAX_BLOCKS], ys[MAX_BLOCKS], zs[MAX_BLOCKS], ts[MAX_BLOCKS], cost = 0;
    int n = decode_genome(g, xs, ys, zs, ts, &cost);
    if (n < 0) return;
    const char *tnames[4] = {"", "wood", "stone", "iron"};
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "{\"blocks\": [");
    for (int i = 0; i < n; i++) {
        fprintf(f, "%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",
                (i > 0 ? ", " : ""), xs[i], ys[i], zs[i], tnames[ts[i]]);
    }
    fprintf(f, "]}\n");
    fclose(f);
}

static int find_pair_orbit(int oid) {
    const orbit_t *o = &g_orbits[oid];
    int want_par = 1 - o->par;
    for (int i = 0; i < g_norbits; i++) {
        if (g_orbits[i].u == o->u && g_orbits[i].v == o->v &&
            g_orbits[i].z == o->z && g_orbits[i].par == want_par)
            return i;
    }
    return -1;
}

static void init_seed_genome(genome_t *g, int mode) {
    memset(g, 0, sizeof(*g));
    for (int i = 0; i < g_norbits; i++) {
        const orbit_t *o = &g_orbits[i];
        int u = o->u, v = o->v, z = o->z;
        // Default priority: pillars/core first, inner z=0 next, outer ablative later
        if (u == 3 && z <= 1) g->prio[i] = 0;
        else if (u <= 1) g->prio[i] = 1;
        else if (z == 0 && u <= 5) g->prio[i] = 2;
        else if (z == 0) g->prio[i] = 3;
        else g->prio[i] = 4;

        if (mode == 0) {
            // S1-like lean bunker (cost ~650 so plenty of repair coins!)
            if (u == 0 && z >= 2 && z <= 4) g->mat[i] = 2;
            if (u == 1 && z >= 1 && z <= 3) g->mat[i] = 2;
            if (u == 2 && v <= 1 && z >= 1 && z <= 2) g->mat[i] = 2;
            if (u == 3 && v <= 1 && z >= 0 && z <= 2) g->mat[i] = 2;
            if (z == 0) {
                if (u == 3) g->mat[i] = 2;
                else if (u >= 4 && u <= 7) g->mat[i] = (v <= 1) ? 2 : 1;
            }
        } else if (mode == 1) {
            // Core-top overhang ONLY (no z=1 overhangs! 100% core-supported z>=2 + r=3 wall!)
            if (u == 0 && z >= 2 && z <= 5) g->mat[i] = 2;
            if (u == 1 && z >= 2 && z <= 4) g->mat[i] = 2;
            if (u == 3 && z >= 0 && z <= 3) g->mat[i] = 2;
            if (z == 0 && u >= 4 && u <= 8) g->mat[i] = (v <= 1) ? 2 : 1;
        } else if (mode == 2) {
            // Iron baseplate at r=1,2 z=1 + wood/stone ablative + lean ram lanes
            if (u == 0 && z >= 2 && z <= 4) g->mat[i] = 2;
            if (u == 1 && z == 1) g->mat[i] = 3;
            if (u == 1 && z >= 2 && z <= 3) g->mat[i] = 2;
            if (u == 2 && v == 0 && z == 1) g->mat[i] = 3; // Wait: v==0 supports u=1,v=0; v==1 supports corners!
            if (u == 2 && v <= 1 && z == 1) g->mat[i] = 2;
            if (u == 2 && v <= 1 && z == 2) g->mat[i] = 2;
            if (u == 3 && v <= 1 && z >= 0 && z <= 2) g->mat[i] = 2;
            if (z == 0 && u == 3) g->mat[i] = 2;
            if (z == 0 && u >= 5 && u <= 8) g->mat[i] = (v <= 1) ? 2 : 1;
        }
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    build_orbits();
    printf("Built %d parity-D4 orbits.\n", g_norbits);

    int n_train = 250;
    int n_val = 1500;
    init_sieges(n_train + n_val, 2026122209ULL);

    int pair_oid[MAX_ORBITS];
    for (int i = 0; i < g_norbits; i++) pair_oid[i] = find_pair_orbit(i);

    genome_t best_global;
    double best_global_val = -1.0;

    rng_t rng;
    rng_seed(&rng, 7777777ULL);

    for (int mode = 0; mode < 3; mode++) {
        genome_t cur, best_run;
        init_seed_genome(&cur, mode);
        int cost = 0;
        double cur_sc = eval_genome(&cur, 0, n_train, &cost);
        // If mode 2 invalid/overbudget, fall back to stone z1
        if (cur_sc < 0) {
            for (int i = 0; i < g_norbits; i++) if (cur.mat[i] == 3) cur.mat[i] = 2;
            cur_sc = eval_genome(&cur, 0, n_train, &cost);
        }
        best_run = cur;
        double best_run_sc = cur_sc;
        printf("\n[Mode %d] Start: train=%.3f, cost=%d\n", mode, cur_sc, cost);

        int iters = 900;
        double t_start = (double)clock() / CLOCKS_PER_SEC;
        for (int it = 0; it < iters; it++) {
            genome_t cand = cur;
            double progress = (double)it / (double)iters;
            double temp = 0.08 * pow(0.02, progress);

            int op = (int)(rng_next(&rng) % 100);
            if (op < 35) {
                // Mutate full D4 orbit (both parities) material
                int oid = (int)(rng_next(&rng) % (uint64_t)g_norbits);
                uint8_t nm = (uint8_t)(rng_next(&rng) & 3ULL);
                // Bias away from iron unless inner u <= 2
                if (nm == 3 && g_orbits[oid].u > 2) nm = (uint8_t)(rng_next(&rng) % 3);
                cand.mat[oid] = nm;
                if (pair_oid[oid] >= 0) cand.mat[pair_oid[oid]] = nm;
            } else if (op < 55) {
                // Mutate single parity orbit (enables checkerboards!)
                int oid = (int)(rng_next(&rng) % (uint64_t)g_norbits);
                uint8_t nm = (uint8_t)(rng_next(&rng) & 3ULL);
                if (nm == 3 && g_orbits[oid].u > 2) nm = (uint8_t)(rng_next(&rng) % 3);
                cand.mat[oid] = nm;
            } else if (op < 75) {
                // Budget-neutral-ish 2-orbit swap/modify
                int o1 = (int)(rng_next(&rng) % (uint64_t)g_norbits);
                int o2 = (int)(rng_next(&rng) % (uint64_t)g_norbits);
                uint8_t m1 = (uint8_t)(rng_next(&rng) % 3); // 0,1,2
                uint8_t m2 = (uint8_t)(rng_next(&rng) & 3ULL);
                if (m2 == 3 && g_orbits[o2].u > 2) m2 = 2;
                cand.mat[o1] = m1;
                if (pair_oid[o1] >= 0) cand.mat[pair_oid[o1]] = m1;
                cand.mat[o2] = m2;
                if (pair_oid[o2] >= 0) cand.mat[pair_oid[o2]] = m2;
            } else if (op < 88) {
                // Column grow/shrink at random (u, v)
                int oid = (int)(rng_next(&rng) % (uint64_t)g_norbits);
                int u = g_orbits[oid].u, v = g_orbits[oid].v;
                int h = (int)(rng_next(&rng) % 6); // 0..5
                uint8_t m = (uint8_t)(1 + (rng_next(&rng) % 2)); // wood or stone
                for (int i = 0; i < g_norbits; i++) {
                    if (g_orbits[i].u == u && g_orbits[i].v == v) {
                        if (g_orbits[i].z <= h) {
                            if (cand.mat[i] == 0) cand.mat[i] = m;
                        } else {
                            cand.mat[i] = 0;
                        }
                    }
                }
            } else {
                // Mutate repair priority of a D4 orbit
                int oid = (int)(rng_next(&rng) % (uint64_t)g_norbits);
                if (cand.mat[oid] == 0) continue;
                uint8_t np = (uint8_t)(rng_next(&rng) & 7ULL);
                cand.prio[oid] = np;
                if (pair_oid[oid] >= 0) cand.prio[pair_oid[oid]] = np;
            }

            int ccost = 0;
            // Fast pre-screen on 60 sieges first!
            double quick = eval_genome(&cand, 0, 60, &ccost);
            if (quick < 0) continue;
            if (quick + 0.45 < cur_sc) continue;

            double sc = eval_genome(&cand, 0, n_train, &ccost);
            if (sc < 0) continue;

            double diff = sc - cur_sc;
            if (diff >= 0.0 || rng_uniform(&rng) < exp(diff / temp)) {
                cur = cand;
                cur_sc = sc;
                if (sc > best_run_sc) {
                    best_run = cand;
                    best_run_sc = sc;
                    printf("  iter %4d: train=%.3f cost=%d\n", it, sc, ccost);
                }
            }
        }
        int bcost = 0;
        double val_sc = eval_genome(&best_run, n_train, n_val, &bcost);
        double dt = (double)clock() / CLOCKS_PER_SEC - t_start;
        printf("[Mode %d] Done in %.1fs: train=%.3f, VAL(2000)=%.3f, cost=%d\n",
               mode, dt, best_run_sc, val_sc, bcost);
        if (val_sc > best_global_val) {
            best_global_val = val_sc;
            best_global = best_run;
            save_genome_json(&best_global, "cand_best.json");
        }
    }

    // Single fast greedy polish pass on 400 sieges
    printf("\nGreedy coordinate polish on best_global (start val=%.3f)...\n", best_global_val);
    int improved = 1;
    int pass = 0;
    while (improved && pass < 1) {
        improved = 0;
        pass++;
        double base_sc = eval_genome(&best_global, 0, 400, NULL);
        for (int oid = 0; oid < g_norbits; oid++) {
            const orbit_t *o = &g_orbits[oid];
            if (o->par == 1 && pair_oid[oid] >= 0) continue;
            uint8_t orig1 = best_global.mat[oid];
            int p2 = pair_oid[oid];
            uint8_t orig2 = (p2 >= 0) ? best_global.mat[p2] : 0;
            int max_m = (o->u <= 2) ? 3 : 2;
            for (int m = 0; m <= max_m; m++) {
                if (m == orig1 && (p2 < 0 || m == orig2)) continue;
                best_global.mat[oid] = (uint8_t)m;
                if (p2 >= 0) best_global.mat[p2] = (uint8_t)m;
                int ccost = 0;
                double q = eval_genome(&best_global, 0, 100, &ccost);
                if (q > base_sc - 0.05) {
                    double sc = eval_genome(&best_global, 0, 400, &ccost);
                    if (sc > base_sc + 0.02) {
                        base_sc = sc;
                        orig1 = (uint8_t)m;
                        orig2 = (uint8_t)m;
                        improved = 1;
                        save_genome_json(&best_global, "cand_best.json");
                        printf("  [Polish oid=%d u=%d v=%d z=%d -> m=%d] sc=%.3f cost=%d\n",
                               oid, o->u, o->v, o->z, m, sc, ccost);
                        continue;
                    }
                }
                best_global.mat[oid] = orig1;
                if (p2 >= 0) best_global.mat[p2] = orig2;
            }
        }
    }
    int fcost = 0;
    double final_val = eval_genome(&best_global, n_train, n_val, &fcost);
    printf("\nFINAL BEST: VAL(2000)=%.3f, cost=%d -> saved to cand_best.json\n", final_val, fcost);
    save_genome_json(&best_global, "cand_best.json");
    return 0;
}
