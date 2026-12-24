#include <stdio.h>
#include "sim.c"

void trace_sieges(int nblocks, const int *xs, const int *ys, const int *zs, const int *types, int num_sieges) {
    int16_t init_hp[NCELLS], hp[NCELLS];
    uint8_t init_btype[NCELLS], btype[NCELLS];
    memset(init_hp, 0, sizeof(init_hp));
    memset(init_btype, 0, sizeof(init_btype));
    int init_cost = 0;
    int *cell_ids = malloc(sizeof(int) * nblocks);
    for (int i = 0; i < nblocks; i++) {
        int id = idx3(xs[i], ys[i], zs[i]);
        cell_ids[i] = id;
        init_hp[id] = BLOCK_HP[types[i]];
        init_btype[id] = (uint8_t)types[i];
        init_cost += BLOCK_COST[types[i]];
    }
    int path[128];
    uint8_t shot_kinds[128];

    for (int s = 0; s < num_sieges; s++) {
        RNG rng;
        rng_seed(&rng, 12345ULL + (uint64_t)s * 1000003ULL);
        memcpy(hp, init_hp, sizeof(hp));
        memcpy(btype, init_btype, sizeof(btype));
        int coins = 1000 - init_cost;
        int core_hp = 100;
        printf("=== Siege %d (init_cost=%d, init_coins=%d) ===\n", s, init_cost, coins);

        for (int wave = 1; wave <= 40; wave++) {
            int nb = 4 + wave, nf = (wave % 2 == 0) ? wave : 0, ns = nb + nf;
            for (int i = 0; i < nb; i++) shot_kinds[i] = 0;
            for (int i = 0; i < nf; i++) shot_kinds[nb + i] = 1;
            for (int i = ns - 1; i > 0; i--) {
                int j = (int)(rng_next(&rng) % (uint64_t)(i + 1));
                uint8_t tmp = shot_kinds[i]; shot_kinds[i] = shot_kinds[j]; shot_kinds[j] = tmp;
            }
            int broken_b = 0, collapsed = 0, burned = 0, b_core_dmg = 0, r_core_dmg = 0;
            for (int k = 0; k < ns; k++) {
                double x0, y0, n1, n2;
                random_edge_point(&rng, &x0, &y0);
                rng_normal2(&rng, &n1, &n2);
                double h_mid = rng_range(&rng, 3.0, 9.0);
                if (shot_kinds[k] == 0) {
                    int nc = trace_parabola(x0, y0, 12.0 + 1.6*n1, 12.0 + 1.6*n2, h_mid, path);
                    int dmg = 60 + 6 * wave;
                    for (int c = 0; c < nc; c++) {
                        int cid = path[c];
                        int cz = cid / (GX*GY), cy = (cid % (GX*GY)) / GX, cx = cid % GX;
                        if (is_core(cx, cy, cz)) { core_hp -= dmg; b_core_dmg += dmg; break; }
                        if (hp[cid] > 0) {
                            if (hp[cid] > dmg) { hp[cid] -= dmg; break; }
                            else { dmg -= hp[cid]; hp[cid] = 0; btype[cid] = 0; broken_b++; collapsed += check_support(hp, btype); if (dmg <= 0) break; }
                        }
                    }
                    if (core_hp <= 0) break;
                } else {
                    int nc = trace_parabola(x0, y0, 12.0 + 2.4*n1, 12.0 + 2.4*n2, h_mid, path);
                    for (int c = 0; c < nc; c++) {
                        int cid = path[c];
                        int cz = cid / (GX*GY), cy = (cid % (GX*GY)) / GX, cx = cid % GX;
                        if (is_core(cx, cy, cz)) break;
                        if (hp[cid] > 0) {
                            if (btype[cid] == 1) {
                                int before = 0; for (int q=0;q<NCELLS;q++) if(hp[q]>0) before++;
                                burn_fire(cid, hp, btype);
                                int after = 0; for (int q=0;q<NCELLS;q++) if(hp[q]>0) after++;
                                burned += (before - after);
                            }
                            break;
                        }
                    }
                }
            }
            if (core_hp > 0 && wave % 3 == 0) {
                for (int r = 0; r < 2; r++) {
                    double x0, y0; random_edge_point(&rng, &x0, &y0);
                    int nc = trace_ram(x0, y0, rng_range(&rng, 11.1, 12.9), rng_range(&rng, 11.1, 12.9), path);
                    int dmg = 200 + 20 * wave;
                    for (int c = 0; c < nc; c++) {
                        int cid = path[c];
                        int cy = (cid % (GX*GY)) / GX, cx = cid % GX;
                        if (is_core(cx, cy, 0)) { core_hp -= dmg; r_core_dmg += dmg; break; }
                        if (hp[cid] > 0) {
                            if (hp[cid] > dmg) { hp[cid] -= dmg; break; }
                            else { dmg -= hp[cid]; hp[cid] = 0; btype[cid] = 0; broken_b++; collapsed += check_support(hp, btype); if (dmg <= 0) break; }
                        }
                    }
                    if (core_hp <= 0) break;
                }
            }
            int rep_spent = 0, rep_cnt = 0, unrep_cnt = 0;
            if (core_hp > 0 && wave < 40) {
                for (int i = 0; i < nblocks; i++) {
                    int cid = cell_ids[i];
                    if (hp[cid] > 0) continue;
                    int t = types[i], c = BLOCK_COST[t], z = zs[i];
                    int can = (z == 0) || (z == 2 && (xs[i]==11||xs[i]==12) && (ys[i]==11||ys[i]==12)) || (hp[cid - GX*GY] > 0);
                    if (can && coins >= c) { coins -= c; hp[cid] = BLOCK_HP[t]; btype[cid] = t; rep_spent += c; rep_cnt++; }
                    else unrep_cnt++;
                }
            }
            printf("  W%2d: core=%3d (b_dmg=%3d, r_dmg=%3d) broke=%2d coll=%2d burn=%2d | rep=%2d (-%3dc -> %3dc left) unrep=%2d\n",
                   wave, core_hp, b_core_dmg, r_core_dmg, broken_b, collapsed, burned, rep_cnt, rep_spent, coins, unrep_cnt);
            if (core_hp <= 0) break;
        }
    }
    free(cell_ids);
}
