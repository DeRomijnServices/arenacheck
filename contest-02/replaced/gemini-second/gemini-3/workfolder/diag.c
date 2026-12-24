
typedef unsigned long long u64;
typedef unsigned char u8;
typedef unsigned int u32;
#define sqrt __builtin_sqrt
#define log __builtin_log
#define floor __builtin_floor
#define fabs __builtin_fabs
#include "sim.c"

void diagnose_one(const BlockSpec *blocks, int n_blocks, u64 seed, int *wave_log) {
    // wave_log[wave * 8 + k]:
    // 0: core_hp_after
    // 1: coins_before_repair
    // 2: coins_after_repair
    // 3: skipped_unrepairable (missing blocks with no support below!)
    // 4: b_dmg_to_core_this_wave
    // 5: r_dmg_to_core_this_wave
    // 6: last_cell_before_boulder_core_hit (encoded x*1000+y*10+z)
    // 7: collapsed_this_wave
    zero_ints(wave_log, 41 * 8);
    int init_cost = 0;
    for (int i = 0; i < n_blocks; i++) init_cost += BLOCK_COST[blocks[i].type];

    int hp[5760]; u8 btype[5760]; int active[5760]; int path[128];
    static const int fdx[6] = {0, 1, -1, 0, 0, 0};
    static const int fdy[6] = {0, 0, 0, 1, -1, 0};
    static const int fdz[6] = {1, 0, 0, 0, 0, -1};

    RNG rng; rng_seed(&rng, seed);
    zero_ints(hp, 5760); zero_u8(btype, 5760, 0);
    int active_cnt = 0;
    for (int i = 0; i < n_blocks; i++) {
        int id = idx(blocks[i].x, blocks[i].y, blocks[i].z);
        hp[id] = BLOCK_HP[blocks[i].type];
        btype[id] = (u8)blocks[i].type;
        active[active_cnt++] = id;
    }
    int coins = 1000 - init_cost, core_hp = 100;
    for (int wave = 1; wave <= 40; wave++) {
        int nb = 4 + wave, nf = (wave%2==0)?wave:0, nr = (wave%3==0)?2:0, na = nb + nf;
        AerialShot aerial[96];
        for (int i = 0; i < nb; i++) {
            aerial[i].kind = 0; draw_edge_point(&rng, &aerial[i].x0, &aerial[i].y0);
            aerial[i].x1 = 12.0 + rng_normal(&rng, 1.6); aerial[i].y1 = 12.0 + rng_normal(&rng, 1.6);
            aerial[i].h_mid = rng_range(&rng, 3.0, 9.0);
        }
        for (int i = 0; i < nf; i++) {
            int k = nb + i; aerial[k].kind = 1; draw_edge_point(&rng, &aerial[k].x0, &aerial[k].y0);
            aerial[k].x1 = 12.0 + rng_normal(&rng, 2.4); aerial[k].y1 = 12.0 + rng_normal(&rng, 2.4);
            aerial[k].h_mid = rng_range(&rng, 3.0, 9.0);
        }
        for (int i = na - 1; i > 0; i--) {
            int j = (int)(rng_uniform(&rng) * (double)(i + 1)); if (j > i) j = i;
            AerialShot tmp = aerial[i]; aerial[i] = aerial[j]; aerial[j] = tmp;
        }
        RamShot rams[2];
        for (int i = 0; i < nr; i++) {
            draw_edge_point(&rng, &rams[i].x0, &rams[i].y0);
            rams[i].x1 = rng_range(&rng, 11.1, 12.9); rams[i].y1 = rng_range(&rng, 11.1, 12.9);
        }
        int bd = 60 + 6*wave, b_core = 0, r_core = 0, coll = 0, last_entry = -1;
        for (int i = 0; i < na && core_hp > 0; i++) {
            int nc = trace_parabola(aerial[i].x0, aerial[i].y0, aerial[i].x1, aerial[i].y1, aerial[i].h_mid, path);
            if (aerial[i].kind == 0) {
                int dmg = bd;
                for (int p = 0; p < nc && dmg > 0; p++) {
                    int id = path[p]; int z = id/576, rem = id%576, y = rem/24, x = rem%24;
                    if (is_core(x, y, z)) {
                        core_hp -= dmg; b_core += dmg;
                        if (p > 0) {
                            int pid = path[p-1]; int pz=pid/576, pr=pid%576;
                            last_entry = (pr%24)*1000 + (pr/24)*10 + pz;
                        }
                        break;
                    }
                    if (hp[id] > 0) {
                        if (hp[id] > dmg) { hp[id] -= dmg; dmg = 0; }
                        else { dmg -= hp[id]; hp[id] = 0; btype[id] = 0; coll += check_support(hp, btype, active, &active_cnt); }
                    }
                }
            } else {
                for (int p = 0; p < nc; p++) {
                    int id = path[p]; int z = id/576, rem = id%576;
                    if (is_core(rem%24, rem/24, z)) break;
                    if (hp[id] > 0) {
                        if (btype[id] == WOOD) {
                            int fq[8], burned = 0; hp[id] = 0; btype[id] = 0; fq[burned++] = id;
                            for (int fh = 0; fh < burned && burned < 8; fh++) {
                                int uid = fq[fh], uz=uid/576, ur=uid%576, uy=ur/24, ux=ur%24;
                                for (int dir = 0; dir < 6; dir++) {
                                    int nx=ux+fdx[dir], ny=uy+fdy[dir], nz=uz+fdz[dir];
                                    if ((u32)nx<24u && (u32)ny<24u && (u32)nz<10u) {
                                        int nid = idx(nx, ny, nz);
                                        if (hp[nid]>0 && btype[nid]==WOOD) {
                                            hp[nid]=0; btype[nid]=0; fq[burned++]=nid;
                                            if (burned==8) break;
                                        }
                                    }
                                }
                            }
                            coll += check_support(hp, btype, active, &active_cnt);
                        }
                        break;
                    }
                }
            }
        }
        int rd = 200 + 20*wave;
        for (int i = 0; i < nr && core_hp > 0; i++) {
            int nc = trace_ram(rams[i].x0, rams[i].y0, rams[i].x1, rams[i].y1, path);
            int dmg = rd;
            for (int p = 0; p < nc && dmg > 0; p++) {
                int id = path[p]; int rem = id%576;
                if (is_core(rem%24, rem/24, 0)) { core_hp -= dmg; r_core += dmg; break; }
                if (hp[id] > 0) {
                    if (hp[id] > dmg) { hp[id] -= dmg; dmg = 0; }
                    else { dmg -= hp[id]; hp[id] = 0; btype[id] = 0; coll += check_support(hp, btype, active, &active_cnt); }
                }
            }
        }
        int c_before = coins, unrep = 0;
        if (core_hp > 0 && wave < 40) {
            for (int i = 0; i < n_blocks; i++) {
                int x=blocks[i].x, y=blocks[i].y, z=blocks[i].z, id=idx(x,y,z);
                if (hp[id] > 0) continue;
                int supp = (z==0) || is_on_core(x,y,z) || (hp[id-576]>0);
                if (!supp) { unrep++; continue; }
                int c = BLOCK_COST[blocks[i].type];
                if (coins >= c) { coins -= c; hp[id] = BLOCK_HP[blocks[i].type]; btype[id] = (u8)blocks[i].type; active[active_cnt++] = id; }
            }
        }
        int *row = &wave_log[wave * 8];
        row[0] = core_hp; row[1] = c_before; row[2] = coins; row[3] = unrep;
        row[4] = b_core; row[5] = r_core; row[6] = last_entry; row[7] = coll;
        if (core_hp <= 0) break;
    }
}
