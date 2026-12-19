#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define GRID_X 24
#define GRID_Y 24
#define GRID_Z 10

typedef struct { uint64_t s[4]; } RNG;
static inline uint64_t rotl(const uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
static inline uint64_t rng_next(RNG *r) {
    const uint64_t result = rotl(r->s[1] * 5, 7) * 9;
    const uint64_t t = r->s[1] << 17;
    r->s[2] ^= r->s[0]; r->s[3] ^= r->s[1]; r->s[1] ^= r->s[2]; r->s[0] ^= r->s[3];
    r->s[2] ^= t; r->s[3] = rotl(r->s[3], 45);
    return result;
}
static inline void rng_seed(RNG *r, uint64_t seed) {
    for (int i = 0; i < 4; i++) {
        seed += 0x9e3779b97f4a7c15ULL;
        uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        r->s[i] = z ^ (z >> 31);
    }
}
static inline double rng_uniform(RNG *r) { return (rng_next(r) >> 11) * (1.0 / 9007199254740992.0); }
static inline double rng_normal(RNG *r) {
    double u1 = rng_uniform(r), u2 = rng_uniform(r);
    if (u1 < 1e-12) u1 = 1e-12;
    return sqrt(-2.0 * log(u1)) * cos(6.2831853071795864769 * u2);
}
static inline int is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}
static void insert_sort(double *arr, int n) {
    for (int i = 1; i < n; i++) {
        double v = arr[i]; int j = i - 1;
        while (j >= 0 && arr[j] > v) { arr[j+1] = arr[j]; j--; }
        arr[j+1] = v;
    }
}

int hit_core[GRID_X][GRID_Y][GRID_Z];
int miss_core[GRID_X][GRID_Y][GRID_Z];

int main() {
    RNG rng;
    rng_seed(&rng, 42);
    int N = 200000;
    int total_hitting = 0;
    for (int s = 0; s < N; s++) {
        int edge = (int)(rng_next(&rng) & 3);
        double pos = 0.5 + rng_uniform(&rng) * 23.0;
        double sx, sy;
        if (edge == 0) { sx = 0.0; sy = pos; }
        else if (edge == 1) { sx = 24.0; sy = pos; }
        else if (edge == 2) { sx = pos; sy = 0.0; }
        else { sx = pos; sy = 24.0; }
        double tx = 12.0 + rng_normal(&rng) * 1.6;
        double ty = 12.0 + rng_normal(&rng) * 1.6;
        double h_mid = 3.0 + rng_uniform(&rng) * 6.0;
        double vx = tx - sx, vy = ty - sy;
        double a = 3.0 - 4.0 * h_mid, b = 4.0 * h_mid - 2.5, c = 0.5;
        double t_end = (-b - sqrt(b*b - 4*a*c)) / (2*a);

        double ts[96]; int nt = 0;
        ts[nt++] = 0.0; ts[nt++] = t_end;
        if (fabs(vx) > 1e-9) for (int k = 0; k <= 24; k++) { double t = (k - sx)/vx; if (t > 0 && t < t_end) ts[nt++] = t; }
        if (fabs(vy) > 1e-9) for (int k = 0; k <= 24; k++) { double t = (k - sy)/vy; if (t > 0 && t < t_end) ts[nt++] = t; }
        for (int k = 1; k <= 10; k++) {
            double dk = b*b - 4*a*(c - k);
            if (dk > 0) {
                double sq = sqrt(dk);
                double t1 = (-b + sq)/(2*a), t2 = (-b - sq)/(2*a);
                if (t1 > 0 && t1 < t_end) ts[nt++] = t1;
                if (t2 > 0 && t2 < t_end) ts[nt++] = t2;
            }
        }
        insert_sort(ts, nt);
        int cx[128], cy[128], cz[128], nc = 0;
        int prev_x = -1, prev_y = -1, prev_z = -1;
        int hits = 0;
        for (int i = 0; i < nt - 1; i++) {
            if (ts[i+1] - ts[i] < 1e-11) continue;
            double tm = 0.5 * (ts[i] + ts[i+1]);
            double px = sx + vx*tm, py = sy + vy*tm, pz = (a*tm + b)*tm + c;
            if (px < 0 || px >= 24 || py < 0 || py >= 24 || pz < 0) { if (tm > 0.05) break; continue; }
            if (pz >= 10) continue;
            int ix = (int)floor(px), iy = (int)floor(py), iz = (int)floor(pz);
            if (ix == prev_x && iy == prev_y && iz == prev_z) continue;
            prev_x = ix; prev_y = iy; prev_z = iz;
            if (is_core(ix, iy, iz)) { hits = 1; break; }
            cx[nc] = ix; cy[nc] = iy; cz[nc] = iz; nc++;
        }
        if (hits) total_hitting++;
        for (int i = 0; i < nc; i++) {
            if (hits) hit_core[cx[i]][cy[i]][cz[i]]++;
            else miss_core[cx[i]][cy[i]][cz[i]]++;
        }
    }
    printf("Core hit rate: %.2f%% (%d / %d)\n", 100.0 * total_hitting / N, total_hitting, N);
    // Print by symmetry class (dx, dy, z) where dx <= dy are distances from core
    printf("Symmetry classes (dx, dy, z) with hit_core > 500:\n");
    printf("%3s %3s %2s | %8s %8s | %6s | %6s\n", "dx", "dy", "z", "hit_avg", "miss_avg", "prec%", "cov%");
    for (int z = 0; z < 8; z++) {
        for (int dx = 0; dx <= 6; dx++) {
            for (int dy = dx; dy <= 6; dy++) {
                long long sh = 0, sm = 0; int cnt = 0;
                for (int x = 0; x < 24; x++) for (int y = 0; y < 24; y++) {
                    if (is_core(x, y, z)) continue;
                    int d1 = x < 11 ? 11 - x : (x > 12 ? x - 12 : 0);
                    int d2 = y < 11 ? 11 - y : (y > 12 ? y - 12 : 0);
                    int a1 = d1 < d2 ? d1 : d2, a2 = d1 < d2 ? d2 : d1;
                    if (a1 == dx && a2 == dy) {
                        sh += hit_core[x][y][z];
                        sm += miss_core[x][y][z];
                        cnt++;
                    }
                }
                if (cnt > 0 && sh > 500) {
                    double prec = 100.0 * sh / (sh + sm);
                    double cov = 100.0 * sh / total_hitting;
                    printf("%3d %3d %2d | %8.1f %8.1f | %5.1f%% | %5.1f%% (n=%d)\n",
                           dx, dy, z, (double)sh/cnt, (double)sm/cnt, prec, cov, cnt);
                }
            }
        }
    }
    return 0;
}
