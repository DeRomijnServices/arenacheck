#include <stdio.h>
#include <string.h>
#include "sim.c"

int main() {
    RNG rng;
    rng_seed(&rng, 99999ULL);
    static int core_b[NCELLS], miss_b[NCELLS], ram_c[NCELLS];
    memset(core_b, 0, sizeof(core_b));
    memset(miss_b, 0, sizeof(miss_b));
    memset(ram_c, 0, sizeof(ram_c));

    int total_b = 200000, hit_core_b = 0;
    int path[128];
    for (int i = 0; i < total_b; i++) {
        double x0, y0, n1, n2;
        random_edge_point(&rng, &x0, &y0);
        rng_normal2(&rng, &n1, &n2);
        double h_mid = rng_range(&rng, 3.0, 9.0);
        double xT = 12.0 + 1.6 * n1, yT = 12.0 + 1.6 * n2;
        int nc = trace_parabola(x0, y0, xT, yT, h_mid, path);
        int core_idx = -1;
        for (int c = 0; c < nc; c++) {
            int cid = path[c];
            int cz = cid / (GX * GY), cy = (cid % (GX * GY)) / GX, cx = cid % GX;
            if (is_core(cx, cy, cz)) { core_idx = c; break; }
        }
        if (core_idx >= 0) {
            hit_core_b++;
            for (int c = 0; c < core_idx; c++) core_b[path[c]]++;
        } else {
            for (int c = 0; c < nc; c++) miss_b[path[c]]++;
        }
    }

    int total_r = 200000;
    for (int i = 0; i < total_r; i++) {
        double x0, y0;
        random_edge_point(&rng, &x0, &y0);
        double xT = rng_range(&rng, 11.1, 12.9), yT = rng_range(&rng, 11.1, 12.9);
        int nc = trace_ram(x0, y0, xT, yT, path);
        for (int c = 0; c < nc; c++) {
            int cid = path[c];
            int cy = (cid % (GX * GY)) / GX, cx = cid % GX;
            if (is_core(cx, cy, 0)) break;
            ram_c[cid]++;
        }
    }

    printf("Boulders hitting core: %d / %d (%.2f%%)\n", hit_core_b, total_b, 100.0 * hit_core_b / total_b);
    printf("\nCross-section along y=11 (x from 6 to 11, z from 0 to 8) - core_hit%% (precision%%):\n");
    for (int z = 8; z >= 0; z--) {
        printf("z=%d: ", z);
        for (int x = 6; x <= 11; x++) {
            int cid = idx3(x, 11, z);
            int ch = core_b[cid], ms = miss_b[cid];
            double pct = 100.0 * ch / hit_core_b;
            double prec = (ch + ms > 0) ? (100.0 * ch / (ch + ms)) : 0.0;
            printf("x=%2d:%4.1f(%3.0f%%) ", x, pct, prec);
        }
        printf("\n");
    }

    // Check what fraction of core-hitting boulders do NOT pass through core-top 2x2 (11..12, 11..12, z=2)
    int hit_top2x2 = 0, hit_top4x4_z2 = 0, hit_side_z1 = 0, hit_side_z0 = 0;
    rng_seed(&rng, 99999ULL);
    for (int i = 0; i < total_b; i++) {
        double x0, y0, n1, n2;
        random_edge_point(&rng, &x0, &y0);
        rng_normal2(&rng, &n1, &n2);
        double h_mid = rng_range(&rng, 3.0, 9.0);
        double xT = 12.0 + 1.6 * n1, yT = 12.0 + 1.6 * n2;
        int nc = trace_parabola(x0, y0, xT, yT, h_mid, path);
        int core_idx = -1;
        for (int c = 0; c < nc; c++) {
            int cid = path[c];
            int cz = cid / (GX * GY), cy = (cid % (GX * GY)) / GX, cx = cid % GX;
            if (is_core(cx, cy, cz)) { core_idx = c; break; }
        }
        if (core_idx < 0) continue;
        int t2 = 0, t4 = 0, s1 = 0, s0 = 0;
        for (int c = 0; c < core_idx; c++) {
            int cid = path[c];
            int cz = cid / (GX * GY), cy = (cid % (GX * GY)) / GX, cx = cid % GX;
            if (cz == 2 && (cx == 11 || cx == 12) && (cy == 11 || cy == 12)) t2 = 1;
            if (cz >= 2 && cx >= 10 && cx <= 13 && cy >= 10 && cy <= 13) t4 = 1;
            if (cz == 1 && cx >= 10 && cx <= 13 && cy >= 10 && cy <= 13) s1 = 1;
            if (cz == 0 && cx >= 10 && cx <= 13 && cy >= 10 && cy <= 13) s0 = 1;
        }
        if (t2) hit_top2x2++;
        else if (t4) hit_top4x4_z2++;
        else if (s1) hit_side_z1++;
        else if (s0) hit_side_z0++;
    }
    printf("\nBreakdown of core-hitting boulders:\n");
    printf("  Pass through (11..12, 11..12, z=2): %.2f%%\n", 100.0 * hit_top2x2 / hit_core_b);
    printf("  Else pass through (10..13, 10..13, z>=2): %.2f%%\n", 100.0 * hit_top4x4_z2 / hit_core_b);
    printf("  Else pass through (10..13, 10..13, z=1): %.2f%%\n", 100.0 * hit_side_z1 / hit_core_b);
    printf("  Else pass through (10..13, 10..13, z=0): %.2f%%\n", 100.0 * hit_side_z0 / hit_core_b);

    printf("\nRam flux at z=0 (x=0..10, y=8..12) in %% of all rams:\n");
    for (int y = 8; y <= 12; y++) {
        printf("y=%2d: ", y);
        for (int x = 0; x <= 10; x++) {
            printf("%4.1f ", 100.0 * ram_c[idx3(x, y, 0)] / total_r);
        }
        printf("\n");
    }
    return 0;
}
