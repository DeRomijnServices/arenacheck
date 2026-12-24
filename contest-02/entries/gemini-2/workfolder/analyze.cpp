#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <algorithm>
#include <vector>

struct Cell { int x, y, z; };
static inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static void sample_edge(std::mt19937_64& rng, double& x0, double& y0) {
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> pos_dist(0.5, 23.5);
    int e = edge_dist(rng);
    double p = pos_dist(rng);
    if (e == 0) { x0 = 0.0; y0 = p; }
    else if (e == 1) { x0 = 24.0; y0 = p; }
    else if (e == 2) { x0 = p; y0 = 0.0; }
    else { x0 = p; y0 = 24.0; }
}

static int trace_parabola(double x0, double y0, double xt, double yt, double h_mid, Cell* out_cells) {
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    double disc = b * b - 4.0 * a * c;
    double u_end = (-b - std::sqrt(disc)) / (2.0 * a);
    double dx = xt - x0, dy = yt - y0;
    if (dx > 1e-12) { double ux = (24.0 - x0) / dx; if (ux >= 0.0 && ux < u_end) u_end = ux; }
    else if (dx < -1e-12) { double ux = (0.0 - x0) / dx; if (ux >= 0.0 && ux < u_end) u_end = ux; }
    if (dy > 1e-12) { double uy = (24.0 - y0) / dy; if (uy >= 0.0 && uy < u_end) u_end = uy; }
    else if (dy < -1e-12) { double uy = (0.0 - y0) / dy; if (uy >= 0.0 && uy < u_end) u_end = uy; }

    double us[96];
    int nu = 0;
    us[nu++] = 0.0; us[nu++] = u_end;
    if (std::abs(dx) > 1e-12) {
        int kmin = std::max(1, (int)std::ceil(std::min(x0, x0 + dx * u_end)));
        int kmax = std::min(23, (int)std::floor(std::max(x0, x0 + dx * u_end)));
        for (int k = kmin; k <= kmax; ++k) {
            double u = (k - x0) / dx;
            if (u > 1e-12 && u < u_end - 1e-12) us[nu++] = u;
        }
    }
    if (std::abs(dy) > 1e-12) {
        int kmin = std::max(1, (int)std::ceil(std::min(y0, y0 + dy * u_end)));
        int kmax = std::min(23, (int)std::floor(std::max(y0, y0 + dy * u_end)));
        for (int k = kmin; k <= kmax; ++k) {
            double u = (k - y0) / dy;
            if (u > 1e-12 && u < u_end - 1e-12) us[nu++] = u;
        }
    }
    for (int kz = 1; kz <= 10; ++kz) {
        double d = b * b - 4.0 * a * (c - kz);
        if (d > 0.0) {
            double sd = std::sqrt(d);
            double u1 = (-b + sd) / (2.0 * a), u2 = (-b - sd) / (2.0 * a);
            if (u1 > 1e-12 && u1 < u_end - 1e-12) us[nu++] = u1;
            if (u2 > 1e-12 && u2 < u_end - 1e-12) us[nu++] = u2;
        }
    }
    std::sort(us, us + nu);
    int ncells = 0;
    for (int i = 0; i + 1 < nu; ++i) {
        if (us[i + 1] - us[i] < 1e-11) continue;
        double um = 0.5 * (us[i] + us[i + 1]);
        int cx = (int)std::floor(x0 + dx * um);
        int cy = (int)std::floor(y0 + dy * um);
        int cz = (int)std::floor((a * um + b) * um + c);
        if (cx < 0 || cx >= 24 || cy < 0 || cy >= 24 || cz < 0 || cz >= 10) continue;
        if (ncells > 0 && out_cells[ncells-1].x == cx && out_cells[ncells-1].y == cy && out_cells[ncells-1].z == cz) continue;
        out_cells[ncells++] = {cx, cy, cz};
    }
    return ncells;
}

int main() {
    std::mt19937_64 rng(12345);
    std::uniform_real_distribution<double> hmid_dist(3.0, 9.0);
    std::normal_distribution<double> b_err(0.0, 1.6);

    const int N = 200000;
    static int tp[24][24][10] = {};
    static int fp[24][24][10] = {};
    Cell path[96];
    int core_hits = 0;

    for (int i = 0; i < N; ++i) {
        double x0, y0; sample_edge(rng, x0, y0);
        double h_mid = hmid_dist(rng);
        double xt = 12.0 + b_err(rng), yt = 12.0 + b_err(rng);
        int nc = trace_parabola(x0, y0, xt, yt, h_mid, path);
        int cidx = -1;
        for (int j = 0; j < nc; ++j) if (is_core(path[j].x, path[j].y, path[j].z)) { cidx = j; break; }
        if (cidx >= 0) {
            core_hits++;
            for (int j = 0; j < cidx; ++j) tp[path[j].x][path[j].y][path[j].z]++;
        } else {
            for (int j = 0; j < nc; ++j) fp[path[j].x][path[j].y][path[j].z]++;
        }
    }

    // Print precision = tp / (tp + fp) for repairable cells!
    // Repairable cells: (11..12, 11..12, z>=2) and outside [9..14]^2
    std::printf("Core tower (11,11,z) TP and Precision:\n");
    for (int z = 2; z < 10; ++z) {
        int t = tp[11][11][z], f = fp[11][11][z];
        std::printf("  z=%d: TP=%6d (%.2f%% of core hits) FP=%6d Prec=%.1f%%\n",
                    z, t, 100.0*t/core_hits, f, 100.0*t/(t+f+1e-9));
    }

    std::printf("\nWall at x=8, y=8..12, z=0..8 TP / Precision:\n");
    for (int y = 8; y <= 11; ++y) {
        std::printf("y=%d: ", y);
        for (int z = 0; z <= 7; ++z) {
            int t = tp[8][y][z], f = fp[8][y][z];
            std::printf("z%d:%.0f%%(%d) ", z, 100.0*t/(t+f+1e-9), t*1000/core_hits);
        }
        std::printf("\n");
    }

    std::printf("\nNon-repairable inner cells (x=9..11, y=9..11, z=1..4) TP / Precision:\n");
    int coords[5][2] = {{10,11}, {10,10}, {9,11}, {9,10}, {9,9}};
    for (auto& c : coords) {
        int x = c[0], y = c[1];
        std::printf("(%2d,%2d): ", x, y);
        for (int z = 1; z <= 5; ++z) {
            int t = tp[x][y][z], f = fp[x][y][z];
            std::printf("z%d:%.0f%%(%.1f%%) ", z, 100.0*t/(t+f+1e-9), 100.0*t/core_hits);
        }
        std::printf("\n");
    }

    // Also check z=0 boulder + firepot hits at radii r=0..8!
    std::normal_distribution<double> f_err(0.0, 2.4);
    static int fp_z0[24][24] = {};
    static int b_z0[24][24] = {};
    for (int i = 0; i < 100000; ++i) {
        double x0, y0; sample_edge(rng, x0, y0);
        double h_mid = hmid_dist(rng);
        double xt = 12.0 + b_err(rng), yt = 12.0 + b_err(rng);
        int nc = trace_parabola(x0, y0, xt, yt, h_mid, path);
        for (int j = 0; j < nc; ++j) if (path[j].z == 0) b_z0[path[j].x][path[j].y]++;

        sample_edge(rng, x0, y0); h_mid = hmid_dist(rng);
        xt = 12.0 + f_err(rng); yt = 12.0 + f_err(rng);
        nc = trace_parabola(x0, y0, xt, yt, h_mid, path);
        for (int j = 0; j < nc; ++j) if (path[j].z == 0) fp_z0[path[j].x][path[j].y]++;
    }
    std::printf("\nz=0 boulder & firepot hit rate per 100k shots along y=11, x=0..10:\n");
    for (int x = 0; x <= 10; ++x) {
        std::printf("  x=%2d: boulder=%.2f%%  firepot=%.2f%%\n", x, 100.0*b_z0[x][11]/100000.0, 100.0*fp_z0[x][11]/100000.0);
    }
    return 0;
}
