
typedef unsigned long long u64;
#define sqrt __builtin_sqrt
#define log __builtin_log
#define floor __builtin_floor
#define fabs __builtin_fabs

#include "sim.c"

void analyze_core_entries(int n_sieges, u64 seed, double *stats_out) {
    // stats_out[0]: total boulder dmg thrown (waves 1..25)
    // stats_out[1]: boulder dmg that hits bare core
    // stats_out[2]: hits core via TOP (last cell before core has z==2 and x in 11..12, y in 11..12)
    // stats_out[3]: hits core via SIDE z=1 (last cell before core has z==1)
    // stats_out[4]: hits core via SIDE z=0 (last cell before core has z==0)
    // stats_out[5]: hits core via EDGE/CORNER z=2 (last cell before core has z==2, not 11..12x11..12)
    // stats_out[6]: hits core WITHOUT passing through any z>=2 cell in 9..14 x 9..14 AND without passing through x,y in 8 or 15!
    for (int i = 0; i < 10; i++) stats_out[i] = 0.0;
    RNG rng;
    rng_seed(&rng, seed);
    int path[128];
    for (int s = 0; s < n_sieges; s++) {
        for (int wave = 1; wave <= 25; wave++) {
            int nb = 4 + wave;
            int bdmg = 60 + 6 * wave;
            for (int i = 0; i < nb; i++) {
                double x0, y0;
                draw_edge_point(&rng, &x0, &y0);
                double x1 = 12.0 + rng_normal(&rng, 1.6);
                double y1 = 12.0 + rng_normal(&rng, 1.6);
                double h_mid = rng_range(&rng, 3.0, 9.0);
                stats_out[0] += bdmg;
                int nc = trace_parabola(x0, y0, x1, y1, h_mid, path);
                int cidx = -1;
                for (int p = 0; p < nc; p++) {
                    int id = path[p];
                    int z = id / 576, rem = id % 576;
                    if (is_core(rem % 24, rem / 24, z)) { cidx = p; break; }
                }
                if (cidx > 0) {
                    stats_out[1] += bdmg;
                    int pid = path[cidx - 1];
                    int pz = pid / 576, prem = pid % 576, py = prem / 24, px = prem % 24;
                    if (pz == 2 && (px == 11 || px == 12) && (py == 11 || py == 12)) stats_out[2] += bdmg;
                    else if (pz == 1) stats_out[3] += bdmg;
                    else if (pz == 0) stats_out[4] += bdmg;
                    else stats_out[5] += bdmg;

                    // Check if intercepted by 10..13 x 10..13 z>=2 roof!
                    int hit_roof4 = 0, hit_roof6 = 0, hit_wall8 = 0;
                    for (int p = 0; p < cidx; p++) {
                        int id = path[p];
                        int z = id / 576, rem = id % 576, y = rem / 24, x = rem % 24;
                        if (z >= 2 && x >= 10 && x <= 13 && y >= 10 && y <= 13) hit_roof4 = 1;
                        if (z >= 2 && x >= 9 && x <= 14 && y >= 9 && y <= 14) hit_roof6 = 1;
                        if (x == 8 || x == 15 || y == 8 || y == 15) hit_wall8 = 1;
                    }
                    if (!hit_roof4) stats_out[6] += bdmg;
                    if (!hit_roof6) stats_out[7] += bdmg;
                    if (!hit_wall8) stats_out[8] += bdmg;
                }
            }
        }
    }
}
