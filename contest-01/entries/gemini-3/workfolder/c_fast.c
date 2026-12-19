#include <stdio.h>
#include <time.h>
#include "sim.c"

/* Fast identical enforce_support using sparse dist reset */
static uint8_t s_dist[NCELLS];
static int s_dist_init = 0;

static void enforce_support_fast(uint8_t *btype, int16_t *bhp, int *active_cells, int *n_active) {
    if (!s_dist_init) {
        memset(s_dist, 255, sizeof(s_dist));
        s_dist_init = 1;
    }
    int q0[512], q1[512], q2[512];
    int n0 = 0, n1 = 0, n2 = 0;

    int count = *n_active;
    for (int i = 0; i < count; i++) {
        s_dist[active_cells[i]] = 255;
    }
    for (int i = 0; i < count; i++) {
        int c = active_cells[i];
        if (bhp[c] <= 0) continue;
        int z = c / (GX * GY);
        int rem = c % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z == 0 || on_core_top(x, y, z)) {
            s_dist[c] = 0;
            q0[n0++] = c;
        }
    }

    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    for (int i = 0; i < n0; i++) {
        int c = q0[i];
        int z = c / (GX * GY);
        int rem = c % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z + 1 < GZ) {
            int cu = c + GX * GY;
            if (bhp[cu] > 0 && s_dist[cu] > 0) {
                s_dist[cu] = 0;
                q0[n0++] = cu;
            }
        }
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                int cn = idx(nx, ny, z);
                if (bhp[cn] > 0 && s_dist[cn] > 1) {
                    s_dist[cn] = 1;
                    q1[n1++] = cn;
                }
            }
        }
    }
    for (int i = 0; i < n1; i++) {
        int c = q1[i];
        if (s_dist[c] != 1) continue;
        int z = c / (GX * GY);
        int rem = c % (GX * GY);
        int y = rem / GX;
        int x = rem % GX;
        if (z + 1 < GZ) {
            int cu = c + GX * GY;
            if (bhp[cu] > 0 && s_dist[cu] > 1) {
                s_dist[cu] = 1;
                q1[n1++] = cu;
            }
        }
        for (int d = 0; d < 4; d++) {
            int nx = x + dx[d], ny = y + dy[d];
            if (nx >= 0 && nx < GX && ny >= 0 && ny < GY) {
                int cn = idx(nx, ny, z);
                if (bhp[cn] > 0 && s_dist[cn] > 2) {
                    s_dist[cn] = 2;
                    q2[n2++] = cn;
                }
            }
        }
    }
    for (int i = 0; i < n2; i++) {
        int c = q2[i];
        if (s_dist[c] != 2) continue;
        int z = c / (GX * GY);
        if (z + 1 < GZ) {
            int cu = c + GX * GY;
            if (bhp[cu] > 0 && s_dist[cu] > 2) {
                s_dist[cu] = 2;
                q2[n2++] = cu;
            }
        }
    }

    int new_count = 0;
    for (int i = 0; i < count; i++) {
        int c = active_cells[i];
        if (bhp[c] <= 0) continue;
        if (s_dist[c] > 2) {
            bhp[c] = 0;
            btype[c] = EMPTY;
        } else {
            active_cells[new_count++] = c;
        }
    }
    *n_active = new_count;
}

static double evaluate_fast(const BlockSpec *blocks, int n_blocks, const Siege *sieges, int n_sieges) {
    int initial_cost = 0;
    int err = validate_fort(blocks, n_blocks, &initial_cost);
    if (err != 0) return -err;

    long total = 0;
    uint8_t btype[NCELLS];
    int16_t bhp[NCELLS];
    int active[512];
    uint8_t in_active[NCELLS];
    const int fdx[6] = {0, 1, -1, 0, 0, 0};
    const int fdy[6] = {0, 0, 0, 1, -1, 0};
    const int fdz[6] = {1, 0, 0, 0, 0, -1};

    memset(btype, 0, sizeof(btype));
    memset(bhp, 0, sizeof(bhp));
    memset(in_active, 0, sizeof(in_active));

    for (int s = 0; s < n_sieges; s++) {
        const Siege *siege = &sieges[s];
        int n_active = 0;
        for (int i = 0; i < n_blocks; i++) {
            int c = idx(blocks[i].x, blocks[i].y, blocks[i].z);
            btype[c] = (uint8_t)blocks[i].type;
            bhp[c] = (int16_t)STRENGTH[blocks[i].type];
            active[n_active++] = c;
        }
        int coins = 1000 - initial_cost;
        int core_hp = 100;
        int survived = 40;

        for (int w = 1; w <= 40; w++) {
            int ns = siege->nshots[w];
            for (int si = 0; si < ns; si++) {
                const Shot *sh = &siege->shots[w][si];
                if (sh->type == 0 || sh->type == 2) {
                    int dmg = sh->dmg;
                    for (int ci = 0; ci < sh->ncells && dmg > 0; ci++) {
                        int c = sh->cells[ci];
                        int z = c / (GX * GY);
                        int rem = c % (GX * GY);
                        int y = rem / GX;
                        int x = rem % GX;
                        if (is_core(x, y, z)) {
                            core_hp -= dmg;
                            if (core_hp <= 0) { survived = w - 1; goto siege_done; }
                            break;
                        }
                        if (bhp[c] > 0) {
                            if (bhp[c] > dmg) {
                                bhp[c] -= (int16_t)dmg;
                                break;
                            } else {
                                dmg -= bhp[c];
                                bhp[c] = 0;
                                btype[c] = EMPTY;
                                enforce_support_fast(btype, bhp, active, &n_active);
                            }
                        }
                    }
                } else {
                    for (int ci = 0; ci < sh->ncells; ci++) {
                        int c = sh->cells[ci];
                        int z = c / (GX * GY);
                        int rem = c % (GX * GY);
                        int y = rem / GX;
                        int x = rem % GX;
                        if (is_core(x, y, z)) break;
                        if (bhp[c] > 0) {
                            if (btype[c] == WOOD) {
                                int burned[8], nb_b = 0, qh = 0;
                                burned[nb_b++] = c;
                                btype[c] = EMPTY; bhp[c] = 0;
                                while (qh < nb_b && nb_b < 8) {
                                    int cur = burned[qh++];
                                    int cz = cur / (GX * GY), crem = cur % (GX * GY);
                                    int cy = crem / GX, cx = crem % GX;
                                    for (int d = 0; d < 6; d++) {
                                        int nx = cx + fdx[d], ny = cy + fdy[d], nz = cz + fdz[d];
                                        if (nx >= 0 && nx < GX && ny >= 0 && ny < GY && nz >= 0 && nz < GZ) {
                                            int cn = idx(nx, ny, nz);
                                            if (bhp[cn] > 0 && btype[cn] == WOOD) {
                                                btype[cn] = EMPTY; bhp[cn] = 0;
                                                burned[nb_b++] = cn;
                                                if (nb_b == 8) break;
                                            }
                                        }
                                    }
                                }
                                enforce_support_fast(btype, bhp, active, &n_active);
                            }
                            break;
                        }
                    }
                }
            }
            if (coins > 0) {
                for (int i = 0; i < n_active; i++) {
                    if (bhp[active[i]] > 0) in_active[active[i]] = 1;
                }
                for (int i = 0; i < n_blocks; i++) {
                    int x = blocks[i].x, y = blocks[i].y, z = blocks[i].z, t = blocks[i].type;
                    int c = idx(x, y, z);
                    if (bhp[c] > 0) continue;
                    int cost = COST[t];
                    if (coins < cost) continue;
                    if ((z == 0) || on_core_top(x, y, z) || (bhp[idx(x, y, z - 1)] > 0)) {
                        coins -= cost;
                        btype[c] = (uint8_t)t;
                        bhp[c] = (int16_t)STRENGTH[t];
                        if (!in_active[c]) {
                            active[n_active++] = c;
                            in_active[c] = 1;
                        }
                        if (coins == 0) break;
                    }
                }
                for (int i = 0; i < n_active; i++) in_active[active[i]] = 0;
            }
        }
siege_done:
        for (int i = 0; i < n_active; i++) {
            bhp[active[i]] = 0;
            btype[active[i]] = 0;
            in_active[active[i]] = 0;
        }
        total += survived;
    }
    return (double)total / (double)n_sieges;
}

typedef struct {
    int dmin2, dmax2, z;
    int ncells;
    int xs[8], ys[8];
} SymClass;

static SymClass classes[128];
static int n_classes = 0;

static void init_classes(void) {
    n_classes = 0;
    for (int r = 1; r <= 9; r++) {
        int dmax2 = 2 * r - 1;
        int max_z = (r <= 3) ? 5 : ((r == 4) ? 3 : 0);
        for (int dmin2 = 1; dmin2 <= dmax2; dmin2 += 2) {
            if (r >= 6 && dmin2 > 11) continue;
            for (int z = 0; z <= max_z; z++) {
                if (r == 1 && (z == 0 || z == 1)) continue;
                SymClass *sc = &classes[n_classes++];
                sc->dmin2 = dmin2; sc->dmax2 = dmax2; sc->z = z; sc->ncells = 0;
                for (int x = 0; x < 24; x++) {
                    for (int y = 0; y < 24; y++) {
                        int dx2 = abs(2 * x - 23), dy2 = abs(2 * y - 23);
                        int mn = (dx2 < dy2) ? dx2 : dy2, mx = (dx2 > dy2) ? dx2 : dy2;
                        if (mn == dmin2 && mx == dmax2) {
                            sc->xs[sc->ncells] = x; sc->ys[sc->ncells] = y; sc->ncells++;
                        }
                    }
                }
            }
        }
    }
}

/* 0=empty, 1=wood, 2=stone, 3=iron, 4=chk_ws, 5=chk_sw, 6=fb5, 7=sparse_w0, 8=sparse_w1 */
static int resolve_mat(int code, int x, int y, int z) {
    if (code >= 0 && code <= 3) return code;
    if (code == 4) return ((x + y + z) % 2 == 0) ? 1 : 2;
    if (code == 5) return ((x + y + z) % 2 == 0) ? 2 : 1;
    if (code == 6) return ((x + 2 * y + z) % 5 == 0) ? 2 : 1;
    if (code == 7) return ((x + y + z) % 2 == 0) ? 1 : 0;
    if (code == 8) return ((x + y + z) % 2 == 1) ? 1 : 0;
    return 0;
}

typedef struct { double key; int z, x, y, type; } SortItem;
static int cmp_si(const void *a, const void *b) {
    const SortItem *ia = (const SortItem *)a, *ib = (const SortItem *)b;
    if (ia->key != ib->key) return (ia->key < ib->key) ? -1 : 1;
    if (ia->z != ib->z) return ia->z - ib->z;
    if (ia->x != ib->x) return ia->x - ib->x;
    return ia->y - ib->y;
}

static int build_blocks(const int *state, const double *class_prio, BlockSpec *out_blocks) {
    int gm[24][24][10], gc[24][24][10];
    memset(gm, 0, sizeof(gm));
    for (int ci = 0; ci < n_classes; ci++) {
        int code = state[ci];
        if (!code) continue;
        int z = classes[ci].z;
        for (int k = 0; k < classes[ci].ncells; k++) {
            int x = classes[ci].xs[k], y = classes[ci].ys[k];
            int m = resolve_mat(code, x, y, z);
            if (m > 0) { gm[x][y][z] = m; gc[x][y][z] = ci; }
        }
    }
    SortItem items[512];
    int ni = 0;
    for (int x = 0; x < 24; x++) {
        for (int y = 0; y < 24; y++) {
            double cm = -1e18;
            for (int z = 0; z < 10; z++) {
                int m = gm[x][y][z];
                if (!m) continue;
                double rk = class_prio[gc[x][y][z]];
                if (rk > cm) cm = rk;
                items[ni++] = (SortItem){cm, z, x, y, m};
            }
        }
    }
    if (ni > 450) return 0; /* protect stack array 512 */
    qsort(items, (size_t)ni, sizeof(SortItem), cmp_si);
    for (int i = 0; i < ni; i++) out_blocks[i] = (BlockSpec){items[i].x, items[i].y, items[i].z, items[i].type};
    return ni;
}

int main(void) {
    init_classes();
    printf("c_fast: %d symmetry classes.\n", n_classes); fflush(stdout);

    int N_TRAIN = 600;
    int N_VAL = 5000;
    Siege *train_s = alloc_sieges(N_TRAIN, 88888888ULL);
    Siege *val_s = alloc_sieges(N_VAL, 987654321ULL);

    int state[128];
    double prio[128];
    memset(state, 0, sizeof(state));
    for (int ci = 0; ci < n_classes; ci++) {
        prio[ci] = classes[ci].dmax2 * 10.0 + classes[ci].dmin2 * 2.0 + classes[ci].z * 0.5;
        int dmax2 = classes[ci].dmax2, dmin2 = classes[ci].dmin2, z = classes[ci].z;
        if (dmax2 == 1 && z >= 2 && z <= 4) state[ci] = 2;
        else if (dmax2 == 3 && dmin2 == 1 && z >= 0 && z <= 4) state[ci] = 2;
        else if (dmax2 == 3 && dmin2 == 3 && z >= 0 && z <= 3) state[ci] = 2;
        else if (dmax2 == 5 && (dmin2 == 1 || dmin2 == 3) && z >= 0 && z <= 3) state[ci] = 2;
        else if ((dmax2 == 7 || dmax2 == 9 || dmax2 == 11) && dmin2 <= 7 && z == 0) state[ci] = 2;
    }

    BlockSpec blocks[512];
    int nb = build_blocks(state, prio, blocks);
    double best_train = evaluate_fast(blocks, nb, train_s, N_TRAIN);
    double verify_exact = evaluate_fort(blocks, nb, train_s, N_TRAIN, NULL);
    printf("Exactness check: fast=%.6f vs exact=%.6f\n", best_train, verify_exact); fflush(stdout);

    for (int round = 0; round < 6; round++) {
        int imp = 0;
        for (int ci = 0; ci < n_classes; ci++) {
            int orig = state[ci], best_m = orig;
            for (int m = 0; m <= 8; m++) {
                if (m == orig) continue;
                if (m == 3 && classes[ci].dmax2 >= 5) continue;
                if ((m == 7 || m == 8) && classes[ci].z > 0) continue;
                state[ci] = m;
                nb = build_blocks(state, prio, blocks);
                if (nb == 0) continue;
                double sc = evaluate_fast(blocks, nb, train_s, N_TRAIN);
                if (sc > best_train + 1e-7) { best_train = sc; best_m = m; imp = 1; }
            }
            state[ci] = best_m;
        }
        int cost = 0;
        nb = build_blocks(state, prio, blocks);
        validate_fort(blocks, nb, &cost);
        printf("Round %d: train600=%.4f cost=%d nb=%d imp=%d\n", round, best_train, cost, nb, imp); fflush(stdout);
        if (!imp) break;
    }

    RNG rng; rng_seed(&rng, 424242ULL);
    double best_prio[128]; memcpy(best_prio, prio, sizeof(prio));
    for (int it = 0; it < 500; it++) {
        double cp[128]; memcpy(cp, best_prio, sizeof(prio));
        for (int k = 0; k < 2; k++) {
            int ci = (int)(rng_next(&rng) % (uint64_t)n_classes);
            if (state[ci]) cp[ci] = rng_uniform(&rng, 0.0, 300.0);
        }
        nb = build_blocks(state, cp, blocks);
        double sc = evaluate_fast(blocks, nb, train_s, N_TRAIN);
        if (sc > best_train + 1e-7) { best_train = sc; memcpy(best_prio, cp, sizeof(prio)); }
    }

    nb = build_blocks(state, best_prio, blocks);
    int cost = 0; validate_fort(blocks, nb, &cost);
    double val5000 = evaluate_fort(blocks, nb, val_s, N_VAL, NULL);
    printf("FINAL C_FAST: train600=%.4f, val5000=%.4f, cost=%d, nb=%d\n", best_train, val5000, cost, nb); fflush(stdout);

    const char *tname[4] = {"", "wood", "stone", "iron"};
    FILE *fp = fopen("fort_cfast.json", "w");
    fprintf(fp, "{\"blocks\": [");
    for (int i = 0; i < nb; i++) {
        fprintf(fp, "%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",
                (i == 0) ? "" : ", ", blocks[i].x, blocks[i].y, blocks[i].z, tname[blocks[i].type]);
    }
    fprintf(fp, "]}\n");
    fclose(fp);
    free_sieges(train_s); free_sieges(val_s);
    return 0;
}
