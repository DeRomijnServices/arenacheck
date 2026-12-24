// C-native D4-symmetric fort optimizer (hill climbing + simulated annealing)
#include "sim.c"

typedef struct {
    int n_cells;
    int xs[8];
    int ys[8];
    int z;
    int xc, yc;
} Orbit;

static Orbit ORBITS[800];
static int N_ORBITS = 0;
static int ORBIT_AT[24][24][10];

static void init_orbits(void) {
    N_ORBITS = 0;
    for (int x = 0; x < 24; x++)
        for (int y = 0; y < 24; y++)
            for (int z = 0; z < 10; z++)
                ORBIT_AT[x][y][z] = -1;

    for (int z = 0; z < 10; z++) {
        for (int xc = 0; xc <= 11; xc++) {
            for (int yc = xc; yc <= 11; yc++) {
                if (xc == 11 && yc == 11 && z <= 1) continue; // core
                if (z == 0 && xc >= 9 && yc >= 9) continue;   // forbidden ground

                int oid = N_ORBITS++;
                Orbit *o = &ORBITS[oid];
                o->n_cells = 0;
                o->z = z;
                o->xc = xc;
                o->yc = yc;

                int cand_x[8] = {xc, 23 - xc, xc, 23 - xc, yc, 23 - yc, yc, 23 - yc};
                int cand_y[8] = {yc, yc, 23 - yc, 23 - yc, xc, xc, 23 - xc, 23 - xc};
                for (int k = 0; k < 8; k++) {
                    int cx = cand_x[k], cy = cand_y[k];
                    int dup = 0;
                    for (int j = 0; j < o->n_cells; j++) {
                        if (o->xs[j] == cx && o->ys[j] == cy) { dup = 1; break; }
                    }
                    if (!dup) {
                        o->xs[o->n_cells] = cx;
                        o->ys[o->n_cells] = cy;
                        o->n_cells++;
                        ORBIT_AT[cx][cy][z] = oid;
                    }
                }
            }
        }
    }
}

static int build_blocks_from_state(const u8 *ostate, int order_mode, BlockSpec *out_blocks) {
    // Collect orbits sorted by repair priority:
    // Must process z=0..9 in ascending z order so columns repair bottom-up in 1 pass!
    // Within each z, sort orbits by priority score.
    int order[800];
    double prio[800];
    int m = 0;
    for (int i = 0; i < N_ORBITS; i++) {
        if (ostate[i] == EMPTY) continue;
        order[m] = i;
        double dx = (double)ORBITS[i].xc + 0.5 - 12.0;
        double dy = (double)ORBITS[i].yc + 0.5 - 12.0;
        double r = sqrt(dx * dx + dy * dy);
        int z = ORBITS[i].z;
        double p = 0.0;
        if (order_mode == 0) {
            // Strictly z ascending, then r ascending
            p = z * 100.0 + r;
        } else if (order_mode == 1) {
            // Prioritize core spire (xc==11,yc==11) & citadel pillars BEFORE outer ram ring, while keeping columns bottom-up!
            // Note: outer ram ring is ONLY at z=0 (no z>=1 above it), so putting z=0 outer ram ring AFTER z>=1 core/citadel is 100% legal bottom-up!
            if (z == 0 && r > 4.6) p = 5000.0 + r;      // repair ram ring after citadel?
            else p = z * 100.0 + r;
        } else if (order_mode == 2) {
            // Repair z=0 ram ring FIRST (inner to outer), THEN citadel bottom-up!
            if (z == 0 && r > 4.6) p = -100.0 + r;
            else p = z * 100.0 + r;
        } else {
            // Repair core spire (r < 1) z=2..9 FIRST, then z=0 ram ring + pillars, then citadel z>=1!
            if (ORBITS[i].xc == 11 && ORBITS[i].yc == 11) p = -500.0 + z;
            else p = z * 100.0 + r;
        }
        prio[m] = p;
        m++;
    }

    for (int i = 1; i < m; i++) {
        int oi = order[i];
        double pv = prio[i];
        int j = i - 1;
        while (j >= 0 && prio[j] > pv) {
            order[j + 1] = order[j];
            prio[j + 1] = prio[j];
            j--;
        }
        order[j + 1] = oi;
        prio[j + 1] = pv;
    }

    int nb = 0;
    for (int idx_o = 0; idx_o < m; idx_o++) {
        int oid = order[idx_o];
        u8 t = ostate[oid];
        const Orbit *o = &ORBITS[oid];
        for (int k = 0; k < o->n_cells; k++) {
            out_blocks[nb].x = o->xs[k];
            out_blocks[nb].y = o->ys[k];
            out_blocks[nb].z = o->z;
            out_blocks[nb].type = t;
            nb++;
        }
    }
    return nb;
}

double optimize_d4(
    const BlockSpec *init_blocks,
    int n_init,
    int n_iters,
    int n_fast,
    int n_val,
    u64 opt_seed,
    int *out_n_blocks,
    BlockSpec *out_best_blocks
) {
    init_orbits();
    u8 cur_state[800];
    u8 best_state[800];
    u8 cand_state[800];
    zero_u8(cur_state, 800, 0);

    for (int i = 0; i < n_init; i++) {
        int oid = ORBIT_AT[init_blocks[i].x][init_blocks[i].y][init_blocks[i].z];
        if (oid >= 0) cur_state[oid] = (u8)init_blocks[i].type;
    }
    for (int i = 0; i < N_ORBITS; i++) best_state[i] = cur_state[i];

    // Build active candidate pool of orbits worth mutating:
    // - z == 0 and xc >= 1 (all non-border ground cells!)
    // - z >= 1 and xc >= 6 (within radius ~6 of core!)
    int pool[800];
    int n_pool = 0;
    for (int i = 0; i < N_ORBITS; i++) {
        if ((ORBITS[i].z == 0 && ORBITS[i].xc >= 1) ||
            (ORBITS[i].z >= 1 && ORBITS[i].z <= 8 && ORBITS[i].xc >= 7)) {
            pool[n_pool++] = i;
        }
    }

    BlockSpec tmp_blocks[5760];
    int cur_order = 0, best_order = 0;
    int nb = build_blocks_from_state(cur_state, cur_order, tmp_blocks);
    SimStats st_fast, st_val;
    simulate_many(tmp_blocks, nb, n_fast, 10001ULL, 0, &st_fast);
    simulate_many(tmp_blocks, nb, n_val,  50005ULL, 0, &st_val);
    double cur_fast = st_fast.mean_score;
    double cur_val  = st_val.mean_score;
    double best_val = cur_val;

    RNG rng;
    rng_seed(&rng, opt_seed);

    for (int it = 0; it < n_iters; it++) {
        for (int i = 0; i < N_ORBITS; i++) cand_state[i] = cur_state[i];
        int cand_order = cur_order;

        double r_act = rng_uniform(&rng);
        if (r_act < 0.08) {
            // Mutate repair order mode
            cand_order = (int)(rng_next(&rng) & 3ULL);
        } else if (r_act < 0.72) {
            // Single-orbit mutation
            int oid = pool[(int)(rng_uniform(&rng) * n_pool)];
            u8 old_t = cand_state[oid];
            u8 new_t;
            // Bias toward EMPTY(0), WOOD(1), STONE(2), occasionally IRON(3) near core
            int near_core = (ORBITS[oid].xc >= 9 && ORBITS[oid].z >= 1 && ORBITS[oid].z <= 3);
            int max_t = near_core ? 4 : 3;
            do {
                new_t = (u8)(rng_uniform(&rng) * max_t);
            } while (new_t == old_t);
            cand_state[oid] = new_t;
        } else {
            // Two-orbit swap/coupled mutation (helps when near budget cap 1000!)
            int oid1 = pool[(int)(rng_uniform(&rng) * n_pool)];
            int oid2 = pool[(int)(rng_uniform(&rng) * n_pool)];
            int nc1 = (ORBITS[oid1].xc >= 9 && ORBITS[oid1].z >= 1 && ORBITS[oid1].z <= 3) ? 4 : 3;
            int nc2 = (ORBITS[oid2].xc >= 9 && ORBITS[oid2].z >= 1 && ORBITS[oid2].z <= 3) ? 4 : 3;
            cand_state[oid1] = (u8)(rng_uniform(&rng) * nc1);
            cand_state[oid2] = (u8)(rng_uniform(&rng) * nc2);
        }

        int c_nb = build_blocks_from_state(cand_state, cand_order, tmp_blocks);
        int cost = 0;
        if (validate_fort(tmp_blocks, c_nb, &cost) != 0) continue;

        simulate_many(tmp_blocks, c_nb, n_fast, 10001ULL, 0, &st_fast);
        double temp = 0.03 * (1.0 - (double)it / (double)n_iters);
        if (st_fast.mean_score >= cur_fast - temp) {
            simulate_many(tmp_blocks, c_nb, n_val, 50005ULL, 0, &st_val);
            if (st_val.mean_score > best_val) {
                best_val = st_val.mean_score;
                best_order = cand_order;
                for (int i = 0; i < N_ORBITS; i++) best_state[i] = cand_state[i];
                cur_val = st_val.mean_score;
                cur_fast = st_fast.mean_score;
                cur_order = cand_order;
                for (int i = 0; i < N_ORBITS; i++) cur_state[i] = cand_state[i];
            } else if (st_val.mean_score >= cur_val - 0.5 * temp) {
                cur_val = st_val.mean_score;
                cur_fast = st_fast.mean_score;
                cur_order = cand_order;
                for (int i = 0; i < N_ORBITS; i++) cur_state[i] = cand_state[i];
            }
        }
    }

    int final_nb = build_blocks_from_state(best_state, best_order, out_best_blocks);
    *out_n_blocks = final_nb;
    return best_val;
}


double polish_d4(
    const BlockSpec *init_blocks,
    int n_init,
    int n_fast,
    int n_val,
    int *out_n_blocks,
    BlockSpec *out_best_blocks
) {
    init_orbits();
    u8 best_state[800];
    zero_u8(best_state, 800, 0);
    for (int i = 0; i < n_init; i++) {
        int oid = ORBIT_AT[init_blocks[i].x][init_blocks[i].y][init_blocks[i].z];
        if (oid >= 0) best_state[oid] = (u8)init_blocks[i].type;
    }

    int pool[800];
    int n_pool = 0;
    for (int i = 0; i < N_ORBITS; i++) {
        if ((ORBITS[i].z == 0 && ORBITS[i].xc >= 1) ||
            (ORBITS[i].z >= 1 && ORBITS[i].z <= 7 && ORBITS[i].xc >= 7)) {
            pool[n_pool++] = i;
        }
    }

    BlockSpec tmp_blocks[5760];
    int best_order = 0;
    double best_val = -1.0, best_fast = -1.0;
    SimStats st_fast, st_val;

    // First check all 4 order modes on initial state
    for (int om = 0; om < 4; om++) {
        int nb = build_blocks_from_state(best_state, om, tmp_blocks);
        simulate_many(tmp_blocks, nb, n_val, 70007ULL, 0, &st_val);
        if (st_val.mean_score > best_val) {
            best_val = st_val.mean_score;
            best_order = om;
        }
    }
    {
        int nb = build_blocks_from_state(best_state, best_order, tmp_blocks);
        simulate_many(tmp_blocks, nb, n_fast, 30003ULL, 0, &st_fast);
        best_fast = st_fast.mean_score;
    }

    // 2 deterministic passes over every candidate orbit (EMPTY, WOOD, STONE)
    for (int pass = 0; pass < 2; pass++) {
        int improved = 0;
        for (int pi = 0; pi < n_pool; pi++) {
            int oid = pool[pi];
            u8 orig_t = best_state[oid];
            int max_t = (ORBITS[oid].xc >= 10 && ORBITS[oid].z >= 1 && ORBITS[oid].z <= 2) ? 3 : 2;
            for (int nt = 0; nt <= max_t; nt++) {
                if ((u8)nt == orig_t) continue;
                best_state[oid] = (u8)nt;
                int c_nb = build_blocks_from_state(best_state, best_order, tmp_blocks);
                int cost = 0;
                if (validate_fort(tmp_blocks, c_nb, &cost) != 0) continue;
                simulate_many(tmp_blocks, c_nb, n_fast, 30003ULL, 0, &st_fast);
                if (st_fast.mean_score > best_fast + 0.015) {
                    simulate_many(tmp_blocks, c_nb, n_val, 70007ULL, 0, &st_val);
                    if (st_val.mean_score > best_val + 0.003) {
                        best_val = st_val.mean_score;
                        best_fast = st_fast.mean_score;
                        orig_t = (u8)nt;
                        improved++;
                    }
                }
            }
            best_state[oid] = orig_t;
        }
        for (int om = 0; om < 4; om++) {
            if (om == best_order) continue;
            int nb = build_blocks_from_state(best_state, om, tmp_blocks);
            simulate_many(tmp_blocks, nb, n_val, 70007ULL, 0, &st_val);
            if (st_val.mean_score > best_val + 0.002) {
                best_val = st_val.mean_score;
                best_order = om;
                simulate_many(tmp_blocks, nb, n_fast, 30003ULL, 0, &st_fast);
                best_fast = st_fast.mean_score;
            }
        }
        if (!improved) break;
    }

    *out_n_blocks = build_blocks_from_state(best_state, best_order, out_best_blocks);
    return best_val;
}
