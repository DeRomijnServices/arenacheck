
typedef unsigned long long u64;
#define sqrt __builtin_sqrt
#define log __builtin_log
#define floor __builtin_floor
#define fabs __builtin_fabs

#include "sim.c"

void side_threat_heatmap(int n_sieges, u64 seed, int cap_zmax, double *side_core, double *waste) {
    zero_doubles(side_core, 5760);
    zero_doubles(waste, 5760);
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
                int nc = trace_parabola(x0, y0, x1, y1, h_mid, path);
                int cidx = -1, hit_cap = 0;
                for (int p = 0; p < nc; p++) {
                    int id = path[p];
                    int z = id / 576, rem = id % 576, y = rem / 24, x = rem % 24;
                    if ((x == 11 || x == 12) && (y == 11 || y == 12) && z >= 2 && z <= cap_zmax) {
                        hit_cap = 1;
                    }
                    if (is_core(x, y, z)) { cidx = p; break; }
                }
                if (cidx >= 0 && !hit_cap) {
                    for (int p = 0; p < cidx; p++) side_core[path[p]] += bdmg;
                } else if (cidx < 0) {
                    for (int p = 0; p < nc; p++) waste[path[p]] += bdmg;
                }
            }
        }
    }
}
