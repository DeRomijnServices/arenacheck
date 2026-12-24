#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

struct Cell3 { int x, y, z; };
static inline bool in_grid(int x, int y, int z) {
    return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10;
}
static inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}
static inline int idx3(int x, int y, int z) { return (z * 24 + y) * 24 + x; }

void trace_parabola(double x0, double y0, double xt, double yt, double h_mid, std::vector<Cell3>& cells) {
    cells.clear();
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    double t_end = (-b - std::sqrt(b * b - 4.0 * a * c)) / (2.0 * a);
    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0; ts[nt++] = t_end;
    double dx = xt - x0, dy = yt - y0;
    if (std::abs(dx) > 1e-12)
        for (int k = 0; k <= 24; ++k) { double t = (k - x0) / dx; if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t; }
    if (std::abs(dy) > 1e-12)
        for (int k = 0; k <= 24; ++k) { double t = (k - y0) / dy; if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t; }
    for (int k = 1; k <= 10; ++k) {
        double disc = b * b - 4.0 * a * (c - k);
        if (disc > 0.0) {
            double sd = std::sqrt(disc);
            double t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }
    std::sort(ts, ts + nt);
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx);
        int iy = (int)std::floor(y0 + tm * dy);
        int iz = (int)std::floor((a * tm + b) * tm + c);
        if (in_grid(ix, iy, iz)) {
            if (cells.empty() || cells.back().x != ix || cells.back().y != iy || cells.back().z != iz)
                cells.push_back({ix, iy, iz});
        }
    }
}

int main() {
    std::mt19937_64 rng(777);
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> edge_pos(0.5, 23.5);
    std::uniform_real_distribution<double> h_dist(3.0, 9.0);
    std::normal_distribution<double> b_err(0.0, 1.6);

    const int N = 200000;
    int core_hits = 0;
    std::vector<int> hit_before_core(5760, 0);
    std::vector<int> miss_core_pass(5760, 0);
    int top_core_catches = 0;
    int r8_catches_no_top = 0; // passed x=8/15 or y=8/15 ring, didn't pass top of core
    int only_overhang_catches = 0;

    std::vector<Cell3> path;
    for (int i = 0; i < N; ++i) {
        int e = edge_dist(rng);
        double u = edge_pos(rng);
        double x0 = (e==0)?0.0:(e==1)?24.0:u;
        double y0 = (e==2)?0.0:(e==3)?24.0:u;
        double xt = 12.0 + b_err(rng), yt = 12.0 + b_err(rng);
        double hm = h_dist(rng);
        trace_parabola(x0, y0, xt, yt, hm, path);

        int core_idx = -1;
        for (size_t j = 0; j < path.size(); ++j) {
            if (is_core(path[j].x, path[j].y, path[j].z)) { core_idx = (int)j; break; }
        }
        if (core_idx >= 0) {
            core_hits++;
            bool hit_top = false, hit_r8 = false;
            for (int j = 0; j < core_idx; ++j) {
                int x = path[j].x, y = path[j].y, z = path[j].z;
                hit_before_core[idx3(x, y, z)]++;
                if ((x == 11 || x == 12) && (y == 11 || y == 12) && z >= 2) hit_top = true;
                int cheb = std::max(std::abs(2 * x - 23), std::abs(2 * y - 23)); // 1->11..12, 3->10..13, 5->9..14, 7->8..15
                if (cheb == 7) hit_r8 = true;
            }
            if (hit_top) top_core_catches++;
            else if (hit_r8) r8_catches_no_top++;
            else only_overhang_catches++;
        } else {
            for (const auto& c : path) {
                miss_core_pass[idx3(c.x, c.y, c.z)]++;
            }
        }
    }

    std::cout << "Total boulders: " << N << ", Core hits: " << core_hits
              << " (" << (100.0 * core_hits / N) << "%)\n";
    std::cout << "Of core hits: pass top-of-core (11..12,11..12,z>=2): " << (100.0 * top_core_catches / core_hits)
              << "%, else pass R8 (8..15 ring): " << (100.0 * r8_catches_no_top / core_hits)
              << "%, neither: " << (100.0 * only_overhang_catches / core_hits) << "%\n\n";

    // Print ring x z breakdown: ring r = max(|x-11.5|-0.5, |y-11.5|-0.5) -> r=0 is 11..12, r=1 is 10..13, r=2 is 9..14, r=3 is 8..15, r=4 is 7..16
    std::cout << "Ring (r=0:11..12, r=1:10..13, r=2:9..14, r=3:8..15, r=4:7..16) x z:\n";
    std::cout << "Format: [protect% / precision%] per cell-ring-z\n";
    for (int r = 0; r <= 5; ++r) {
        std::cout << "r=" << r << " (" << (r==0?4:8*r) << " cells/z): ";
        for (int z = 0; z < 10; ++z) {
            long long prot = 0, waste = 0;
            for (int y = 0; y < 24; ++y) {
                for (int x = 0; x < 24; ++x) {
                    int cr = std::max(std::abs(2*x - 23), std::abs(2*y - 23)) / 2;
                    if (cr == r) {
                        prot += hit_before_core[idx3(x, y, z)];
                        waste += miss_core_pass[idx3(x, y, z)];
                    }
                }
            }
            if (prot + waste > 0) {
                double p_pct = 100.0 * prot / core_hits;
                double prec = 100.0 * prot / (prot + waste);
                if (p_pct >= 0.5) {
                    std::cout << "z" << z << ":" << std::fixed << std::setprecision(1) << p_pct << "%(" << (int)prec << "%) ";
                }
            }
        }
        std::cout << "\n";
    }
    return 0;
}
