#include <stdio.h>
#include "sim.c"

/* Symmetry classes (dmin_2, dmax_2, z) where dmin_2 = (int)(2*dmin), dmax_2 = (int)(2*dmax) in {1,3,5,...,23} */
typedef struct {
    int dmin2, dmax2, z;
    int ncells;
    int xs[8], ys[8];
} SymClass;

static SymClass classes[256];
static int n_classes = 0;

static void init_classes(void) {
    n_classes = 0;
    for (int r = 1; r <= 11; r++) {
        int dmax2 = 2 * r - 1;
        int max_z = (r <= 4) ? 6 : ((r == 5) ? 3 : 0);
        for (int dmin2 = 1; dmin2 <= dmax2; dmin2 += 2) {
            for (int z = 0; z <= max_z; z++) {
                if (r == 1 && (z == 0 || z == 1)) continue;
                SymClass *sc = &classes[n_classes++];
                sc->dmin2 = dmin2;
                sc->dmax2 = dmax2;
                sc->z = z;
                sc->ncells = 0;
                for (int x = 0; x < 24; x++) {
                    for (int y = 0; y < 24; y++) {
                        int dx2 = abs(2 * x - 23);
                        int dy2 = abs(2 * y - 23);
                        int mn = (dx2 < dy2) ? dx2 : dy2;
                        int mx = (dx2 > dy2) ? dx2 : dy2;
                        if (mn == dmin2 && mx == dmax2) {
                            sc->xs[sc->ncells] = x;
                            sc->ys[sc->ncells] = y;
                            sc->ncells++;
                        }
                    }
                }
            }
        }
    }
}

/* Mat codes: 0=empty, 1=wood, 2=stone, 3=iron, 4=chk12, 5=chk21, 6=fb120 */
static int resolve_mat(int code, int x, int y, int z) {
    if (code >= 0 && code <= 3) return code;
    if (code == 4) return ((x + y + z) % 2 == 0) ? 1 : 2;
    if (code == 5) return ((x + y + z) % 2 == 0) ? 2 : 1;
    if (code == 6) return ((x + 2 * y + z) % 5 == 0) ? 2 : 1;
    return 0;
}

typedef struct {
    double key;
    int z, x, y, type;
} SortItem;

static int cmp_sort_item(const void *a, const void *b) {
    const SortItem *ia = (const SortItem *)a;
    const SortItem *ib = (const SortItem *)b;
    if (ia->key < ib->key) return -1;
    if (ia->key > ib->key) return 1;
    if (ia->z != ib->z) return ia->z - ib->z;
    if (ia->x != ib->x) return ia->x - ib->x;
    return ia->y - ib->y;
}

static int build_blocks(const int *state, const double *class_prio, BlockSpec *out_blocks) {
    int grid_mat[24][24][10];
    int grid_ci[24][24][10];
    memset(grid_mat, 0, sizeof(grid_mat));
    memset(grid_ci, -1, sizeof(grid_ci));

    for (int ci = 0; ci < n_classes; ci++) {
        int code = state[ci];
        if (code == 0) continue;
        int z = classes[ci].z;
        for (int k = 0; k < classes[ci].ncells; k++) {
            int x = classes[ci].xs[k], y = classes[ci].ys[k];
            int m = resolve_mat(code, x, y, z);
            if (m > 0) {
                grid_mat[x][y][z] = m;
                grid_ci[x][y][z] = ci;
            }
        }
    }

    SortItem items[2048];
    int n_items = 0;
    for (int x = 0; x < 24; x++) {
        for (int y = 0; y < 24; y++) {
            double cur_max = -1e18;
            for (int z = 0; z < 10; z++) {
                int m = grid_mat[x][y][z];
                if (m == 0) continue;
                int ci = grid_ci[x][y][z];
                double rk = class_prio[ci];
                if (rk > cur_max) cur_max = rk;
                items[n_items].key = cur_max;
                items[n_items].z = z;
                items[n_items].x = x;
                items[n_items].y = y;
                items[n_items].type = m;
                n_items++;
            }
        }
    }
    qsort(items, (size_t)n_items, sizeof(SortItem), cmp_sort_item);
    for (int i = 0; i < n_items; i++) {
        out_blocks[i].x = items[i].x;
        out_blocks[i].y = items[i].y;
        out_blocks[i].z = items[i].z;
        out_blocks[i].type = items[i].type;
    }
    return n_items;
}

int main(void) {
    init_classes();
    printf("Initialized %d symmetry classes.\n", n_classes);

    int N_TRAIN = 400;
    int N_VAL = 2000;
    Siege *train_s = alloc_sieges(N_TRAIN, 2026121999ULL);
    Siege *val_s = alloc_sieges(N_VAL, 2718281828ULL);

    int state[256];
    double prio[256];
    memset(state, 0, sizeof(state));
    for (int ci = 0; ci < n_classes; ci++) {
        prio[ci] = classes[ci].dmax2 * 10.0 + classes[ci].dmin2 * 2.0 + classes[ci].z * 0.5;
        int dmax2 = classes[ci].dmax2, dmin2 = classes[ci].dmin2, z = classes[ci].z;
        /* Seed from Comp4 */
        if (dmax2 == 1 && z >= 2 && z <= 4) state[ci] = 2;
        else if (dmax2 == 3 && dmin2 == 1 && z >= 0 && z <= 4) state[ci] = 2;
        else if (dmax2 == 3 && dmin2 == 3 && z >= 0 && z <= 3) state[ci] = 2;
        else if (dmax2 == 5 && (dmin2 == 1 || dmin2 == 3) && z >= 0 && z <= 3) state[ci] = 2;
        else if ((dmax2 == 7 || dmax2 == 9 || dmax2 == 11) && dmin2 <= 7 && z == 0) state[ci] = 2;
    }

    BlockSpec blocks[2048];
    int nb = build_blocks(state, prio, blocks);
    double best_train = evaluate_fort(blocks, nb, train_s, N_TRAIN, NULL);
    double init_val = evaluate_fort(blocks, nb, val_s, N_VAL, NULL);
    int cost = 0;
    validate_fort(blocks, nb, &cost);
    printf("Start seed: train400=%.4f, val2000=%.4f, cost=%d, nb=%d\n", best_train, init_val, cost, nb);

    /* Multi-round full coordinate ascent + 2-class column grow/shrink */
    for (int round = 0; round < 8; round++) {
        int improved = 0;
        for (int ci = 0; ci < n_classes; ci++) {
            int orig = state[ci];
            int best_m = orig;
            int max_code = (classes[ci].z == 0 && classes[ci].dmax2 >= 9) ? 6 : 6;
            for (int m = 0; m <= max_code; m++) {
                if (m == orig) continue;
                /* Avoid iron on outer rings */
                if (m == 3 && classes[ci].dmax2 >= 7) continue;
                state[ci] = m;
                nb = build_blocks(state, prio, blocks);
                if (nb == 0) continue;
                double sc = evaluate_fort(blocks, nb, train_s, N_TRAIN, NULL);
                if (sc > best_train + 1e-7) {
                    best_train = sc;
                    best_m = m;
                    improved = 1;
                }
            }
            state[ci] = best_m;
        }
        /* Also test column add (z=0 + z=1 together when z=0 was empty) */
        for (int ci = 0; ci < n_classes; ci++) {
            if (classes[ci].z == 0 && state[ci] == 0 && classes[ci].dmax2 <= 7) {
                /* find z=1,2 in same column */
                int ci1 = -1, ci2 = -1;
                for (int j = 0; j < n_classes; j++) {
                    if (classes[j].dmin2 == classes[ci].dmin2 && classes[j].dmax2 == classes[ci].dmax2) {
                        if (classes[j].z == 1) ci1 = j;
                        if (classes[j].z == 2) ci2 = j;
                    }
                }
                if (ci1 >= 0 && ci2 >= 0) {
                    int o0 = state[ci], o1 = state[ci1], o2 = state[ci2];
                    state[ci] = 2; state[ci1] = 2; state[ci2] = 2;
                    nb = build_blocks(state, prio, blocks);
                    double sc = evaluate_fort(blocks, nb, train_s, N_TRAIN, NULL);
                    if (sc > best_train + 1e-7) {
                        best_train = sc;
                        improved = 1;
                    } else {
                        state[ci] = o0; state[ci1] = o1; state[ci2] = o2;
                    }
                }
            }
        }
        nb = build_blocks(state, prio, blocks);
        validate_fort(blocks, nb, &cost);
        printf("Round %d: train400=%.4f, cost=%d, nb=%d (improved=%d)\n", round, best_train, cost, nb, improved);
        if (!improved) break;
    }

    /* Optimize repair priority per active class! */
    RNG rng;
    rng_seed(&rng, 1234567ULL);
    double best_prio[256];
    memcpy(best_prio, prio, sizeof(prio));
    for (int it = 0; it < 600; it++) {
        double cand_prio[256];
        memcpy(cand_prio, best_prio, sizeof(prio));
        int k_mut = 1 + (int)(rng_next(&rng) % 3ULL);
        for (int k = 0; k < k_mut; k++) {
            int ci = (int)(rng_next(&rng) % (uint64_t)n_classes);
            if (state[ci] == 0) continue;
            cand_prio[ci] = rng_uniform(&rng, 0.0, 300.0);
        }
        nb = build_blocks(state, cand_prio, blocks);
        double sc = evaluate_fort(blocks, nb, train_s, N_TRAIN, NULL);
        if (sc > best_train + 1e-7) {
            best_train = sc;
            memcpy(best_prio, cand_prio, sizeof(prio));
            printf("  Prio iter %d: train400=%.4f\n", it, best_train);
        }
    }

    nb = build_blocks(state, best_prio, blocks);
    validate_fort(blocks, nb, &cost);
    double final_val = evaluate_fort(blocks, nb, val_s, N_VAL, NULL);
    printf("FINAL C_OPT: train400=%.4f, val2000=%.4f (was %.4f), cost=%d, nb=%d\n",
           best_train, final_val, init_val, cost, nb);

    const char *tname[4] = {"", "wood", "stone", "iron"};
    FILE *fp = fopen("fort_copt.json", "w");
    fprintf(fp, "{\"blocks\": [");
    for (int i = 0; i < nb; i++) {
        fprintf(fp, "%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",
                (i == 0) ? "" : ", ", blocks[i].x, blocks[i].y, blocks[i].z, tname[blocks[i].type]);
    }
    fprintf(fp, "]}\n");
    fclose(fp);

    free_sieges(train_s);
    free_sieges(val_s);
    return 0;
}
