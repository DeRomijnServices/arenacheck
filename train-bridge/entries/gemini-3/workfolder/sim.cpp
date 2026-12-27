#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

struct Beam {
    int u, v;
    int mat; // 0=track, 1=wood, 2=steel, 3=cable
    double L, c, s;
    double price_per_m, w_per_m, pull_lim, push_lim, EA;
};

struct EvalResult {
    int valid;          // 1 if valid, 0 if invalid
    int error_code;     // reason if invalid
    double cost;
    int score;
    double continuous_first_fail; // smooth load capacity before first break/collapse
    int num_broken;
    int first_broken;   // -1 if none, -2 if track, >=0 user beam index
    double max_disp_at_pass;
    double max_ratio_at_pass;
    int fail_mode;      // 1=disp, 2=track, 3=user_beam_cascade, 0=reached_2000
    int fail_p;
};

static bool cuts_quadrant_neg_y(double x1, double y1, double x2, double y2, bool left_side) {
    // left_side: check {x < 0 and y < 0}
    // !left_side: check {x > 48 and y < 0} <=> {48 - x < 0 and y < 0}
    double a1 = left_side ? x1 : (48.0 - x1);
    double a2 = left_side ? x2 : (48.0 - x2);

    double ta_lo = 0.0, ta_hi = 1.0;
    if (a1 >= -1e-12 && a2 >= -1e-12) return false;
    if (a1 < -1e-12 && a2 >= -1e-12) {
        ta_hi = -a1 / (a2 - a1);
    } else if (a1 >= -1e-12 && a2 < -1e-12) {
        ta_lo = -a1 / (a2 - a1);
    }

    double ty_lo = 0.0, ty_hi = 1.0;
    if (y1 >= -1e-12 && y2 >= -1e-12) return false;
    if (y1 < -1e-12 && y2 >= -1e-12) {
        ty_hi = -y1 / (y2 - y1);
    } else if (y1 >= -1e-12 && y2 < -1e-12) {
        ty_lo = -y1 / (y2 - y1);
    }

    double lo = std::max(0.0, std::max(ta_lo, ty_lo));
    double hi = std::min(1.0, std::min(ta_hi, ty_hi));
    return (hi - lo) > 1e-9;
}

// Solve symmetric positive-definite (or general symmetric) system A * x = b of size n (n <= 104)
static bool solve_spd_or_lu(int n, const double* A_in, const double* b_in, double* x_out) {
    double L[104 * 104];
    std::memcpy(L, A_in, sizeof(double) * n * n);
    bool chol_ok = true;
    for (int i = 0; i < n; ++i) {
        double sum = L[i * n + i];
        for (int k = 0; k < i; ++k) sum -= L[i * n + k] * L[i * n + k];
        if (sum <= 1e-18 || std::isnan(sum)) {
            chol_ok = false;
            break;
        }
        double diag = std::sqrt(sum);
        L[i * n + i] = diag;
        double inv_diag = 1.0 / diag;
        for (int j = i + 1; j < n; ++j) {
            double s = L[j * n + i];
            for (int k = 0; k < i; ++k) s -= L[j * n + k] * L[i * n + k];
            L[j * n + i] = s * inv_diag;
        }
    }
    if (chol_ok) {
        for (int i = 0; i < n; ++i) {
            double s = b_in[i];
            for (int k = 0; k < i; ++k) s -= L[i * n + k] * x_out[k];
            x_out[i] = s / L[i * n + i];
        }
        for (int i = n - 1; i >= 0; --i) {
            double s = x_out[i];
            for (int k = i + 1; k < n; ++k) s -= L[k * n + i] * x_out[k];
            x_out[i] = s / L[i * n + i];
        }
        return true;
    }

    // Fallback to Gaussian elimination with partial pivoting
    double M[104 * 105];
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) M[i * (n + 1) + j] = A_in[i * n + j];
        M[i * (n + 1) + n] = b_in[i];
    }
    for (int col = 0; col < n; ++col) {
        int piv = col;
        double best = std::abs(M[col * (n + 1) + col]);
        for (int r = col + 1; r < n; ++r) {
            double v = std::abs(M[r * (n + 1) + col]);
            if (v > best) { best = v; piv = r; }
        }
        if (best < 1e-24) return false;
        if (piv != col) {
            for (int j = col; j <= n; ++j) std::swap(M[col * (n + 1) + j], M[piv * (n + 1) + j]);
        }
        double inv = 1.0 / M[col * (n + 1) + col];
        for (int r = col + 1; r < n; ++r) {
            double f = M[r * (n + 1) + col] * inv;
            if (f == 0.0) continue;
            for (int j = col + 1; j <= n; ++j) M[r * (n + 1) + j] -= f * M[col * (n + 1) + j];
        }
    }
    for (int i = n - 1; i >= 0; --i) {
        double s = M[i * (n + 1) + n];
        for (int j = i + 1; j < n; ++j) s -= M[i * (n + 1) + j] * x_out[j];
        x_out[i] = s / M[i * (n + 1) + i];
    }
    return true;
}

extern "C" {

// Joint indexing:
// 0: T0(0,0), 1: T12(48,0), 2: L1(0,-4), 3: R1(48,-4), 4: L2(0,-8), 5: R2(48,-8), 6: LB(-12,0), 7: RB(60,0)
// 8..18: T1(4,0) .. T11(44,0)
// 19..19+n_user-1: user joints
void evaluate_bridge(
    int n_user,
    const double* user_xy, // length 2 * n_user
    int n_beams,
    const int* beam_uv_mat, // length 3 * n_beams: u, v, mat (1=wood, 2=steel, 3=cable)
    int max_train_cap,      // normally 2000
    int fast_mode,          // 0=full sequential, 1=fast binary search + progressive tail
    int* broken_order_out,  // optional array of size 150
    EvalResult* res
) {
    std::memset(res, 0, sizeof(EvalResult));
    res->first_broken = -1;

    if (n_user < 0 || n_user > 40) { res->error_code = 1; return; }
    if (n_beams < 0 || n_beams > 150) { res->error_code = 2; return; }

    const int n_total_joints = 19 + n_user;
    double jx[60], jy[60];
    int ix[60], iy[60];

    const double fixed_xy[8][2] = {
        {0, 0}, {48, 0}, {0, -4}, {48, -4}, {0, -8}, {48, -8}, {-12, 0}, {60, 0}
    };
    for (int i = 0; i < 8; ++i) {
        jx[i] = fixed_xy[i][0];
        jy[i] = fixed_xy[i][1];
    }
    for (int k = 1; k <= 11; ++k) {
        jx[7 + k] = 4.0 * k;
        jy[7 + k] = 0.0;
    }
    for (int i = 0; i < n_user; ++i) {
        double rx = std::round(user_xy[2 * i] * 10.0) / 10.0;
        double ry = std::round(user_xy[2 * i + 1] * 10.0) / 10.0;
        if (rx < -12.0 - 1e-9 || rx > 60.0 + 1e-9 || ry < -12.0 - 1e-9 || ry > 16.0 + 1e-9) {
            res->error_code = 3; return;
        }
        if (ry < -1e-9 && (rx < -1e-9 || rx > 48.0 + 1e-9)) {
            res->error_code = 4; return;
        }
        jx[19 + i] = rx;
        jy[19 + i] = ry;
    }
    for (int i = 0; i < n_total_joints; ++i) {
        ix[i] = (int)std::llround(jx[i] * 10.0);
        iy[i] = (int)std::llround(jy[i] * 10.0);
    }
    for (int i = 19; i < n_total_joints; ++i) {
        for (int j = 0; j < i; ++j) {
            if (ix[i] == ix[j] && iy[i] == iy[j]) {
                res->error_code = 5; return;
            }
        }
    }

    int used_joint[60] = {0};
    const int total_beams = 12 + n_beams;
    Beam beams[162];

    // 12 track pieces: T0-T1, T1-T2, ..., T11-T12
    const int track_nodes[13] = {0, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 1};
    for (int k = 0; k < 12; ++k) {
        Beam& b = beams[k];
        b.u = track_nodes[k];
        b.v = track_nodes[k + 1];
        b.mat = 0;
        b.L = 4.0;
        b.c = 1.0;
        b.s = 0.0;
        b.price_per_m = 0.0;
        b.w_per_m = 0.25;
        b.pull_lim = 150.0;
        b.push_lim = 150.0;
        b.EA = 80000.0;
    }

    double total_cost = 0.0;
    for (int i = 0; i < n_beams; ++i) {
        int u = beam_uv_mat[3 * i];
        int v = beam_uv_mat[3 * i + 1];
        int mat = beam_uv_mat[3 * i + 2];
        if (u < 0 || u >= n_total_joints || v < 0 || v >= n_total_joints || u == v) {
            res->error_code = 6; return;
        }
        if (mat < 1 || mat > 3) { res->error_code = 7; return; }
        used_joint[u] = 1;
        used_joint[v] = 1;

        double dx = jx[v] - jx[u];
        double dy = jy[v] - jy[u];
        double L = std::hypot(dx, dy);
        if (L < 0.5 - 1e-9 || L > 30.0 + 1e-9) {
            res->error_code = 8; return;
        }
        if (cuts_quadrant_neg_y(jx[u], jy[u], jx[v], jy[v], true) ||
            cuts_quadrant_neg_y(jx[u], jy[u], jx[v], jy[v], false)) {
            res->error_code = 9; return;
        }

        Beam& b = beams[12 + i];
        b.u = u;
        b.v = v;
        b.mat = mat;
        b.L = L;
        b.c = dx / L;
        b.s = dy / L;
        if (mat == 1) { // wood
            b.price_per_m = 1.0;
            b.w_per_m = 0.05;
            b.pull_lim = 40.0;
            b.push_lim = std::min(40.0, 1000.0 / (L * L));
            b.EA = 10000.0;
        } else if (mat == 2) { // steel
            b.price_per_m = 5.0;
            b.w_per_m = 0.10;
            b.pull_lim = 200.0;
            b.push_lim = std::min(200.0, 6000.0 / (L * L));
            b.EA = 80000.0;
        } else { // cable
            b.price_per_m = 1.5;
            b.w_per_m = 0.02;
            b.pull_lim = 100.0;
            b.push_lim = 0.0;
            b.EA = 20000.0;
        }
        total_cost += b.price_per_m * L;
    }
    res->cost = total_cost;
    if (total_cost > 800.000001) {
        res->error_code = 10; return;
    }
    for (int i = 19; i < n_total_joints; ++i) {
        if (!used_joint[i]) {
            res->error_code = 11; return;
        }
    }

    // Fold-up check
    const int n_free = 11 + n_user;
    const int ndof = 2 * n_free;
    double K[104 * 104];
    std::memset(K, 0, sizeof(double) * ndof * ndof);

    auto add_beam_K = [&](const Beam& b, double k_val) {
        double kcc = k_val * b.c * b.c;
        double kcs = k_val * b.c * b.s;
        double kss = k_val * b.s * b.s;
        int iu = (b.u >= 8) ? 2 * (b.u - 8) : -1;
        int iv = (b.v >= 8) ? 2 * (b.v - 8) : -1;
        if (iu >= 0) {
            K[iu * ndof + iu] += kcc;
            K[iu * ndof + (iu + 1)] += kcs;
            K[(iu + 1) * ndof + iu] += kcs;
            K[(iu + 1) * ndof + (iu + 1)] += kss;
        }
        if (iv >= 0) {
            K[iv * ndof + iv] += kcc;
            K[iv * ndof + (iv + 1)] += kcs;
            K[(iv + 1) * ndof + iv] += kcs;
            K[(iv + 1) * ndof + (iv + 1)] += kss;
        }
        if (iu >= 0 && iv >= 0) {
            K[iu * ndof + iv] -= kcc;
            K[iu * ndof + (iv + 1)] -= kcs;
            K[(iu + 1) * ndof + iv] -= kcs;
            K[(iu + 1) * ndof + (iv + 1)] -= kss;

            K[iv * ndof + iu] -= kcc;
            K[iv * ndof + (iu + 1)] -= kcs;
            K[(iv + 1) * ndof + iu] -= kcs;
            K[(iv + 1) * ndof + (iu + 1)] -= kss;
        }
    };

    for (int e = 0; e < total_beams; ++e) {
        add_beam_K(beams[e], beams[e].EA / beams[e].L);
    }

    double max_diag = 0.0;
    for (int i = 0; i < ndof; ++i) {
        if (K[i * ndof + i] > max_diag) max_diag = K[i * ndof + i];
    }
    if (max_diag <= 0.0) { res->error_code = 12; return; }
    {
        double M[104 * 104];
        double inv_md = 1.0 / max_diag;
        for (int i = 0; i < ndof * ndof; ++i) M[i] = K[i] * inv_md;
        for (int col = 0; col < ndof; ++col) {
            int piv = col;
            double best = std::abs(M[col * ndof + col]);
            for (int r = col + 1; r < ndof; ++r) {
                double v = std::abs(M[r * ndof + col]);
                if (v > best) { best = v; piv = r; }
            }
            if (best < 1e-10) {
                res->error_code = 12; return; // folds up
            }
            if (piv != col) {
                for (int j = col; j < ndof; ++j) std::swap(M[col * ndof + j], M[piv * ndof + j]);
            }
            double inv = 1.0 / M[col * ndof + col];
            for (int r = col + 1; r < ndof; ++r) {
                double f = M[r * ndof + col] * inv;
                if (f == 0.0) continue;
                for (int j = col + 1; j < ndof; ++j) M[r * ndof + j] -= f * M[col * ndof + j];
            }
        }
    }

    res->valid = 1;

    // Progressive train simulation
    bool broken[162] = {false};
    int cable_indices[150];
    int n_cables = 0;
    for (int e = 12; e < total_beams; ++e) {
        if (beams[e].mat == 3) cable_indices[n_cables++] = e;
    }

    // Precompute dead-load vector (updated only when a beam breaks!)
    double dead_rhs[104] = {0.0};
    for (int e = 0; e < total_beams; ++e) {
        double hw = 0.5 * beams[e].w_per_m * beams[e].L;
        if (beams[e].u >= 8) dead_rhs[2 * (beams[e].u - 8) + 1] -= hw;
        if (beams[e].v >= 8) dead_rhs[2 * (beams[e].v - 8) + 1] -= hw;
    }

    // Precompute base K without active cables (plus all cables slack 1e-8)
    // Rebuilt only when a beam breaks!
    double K_base[104 * 104];
    auto rebuild_K_base = [&]() {
        std::memset(K, 0, sizeof(double) * ndof * ndof);
        for (int e = 0; e < total_beams; ++e) {
            double k_nom = beams[e].EA / beams[e].L;
            if (broken[e] || beams[e].mat == 3) {
                add_beam_K(beams[e], 1e-8 * k_nom);
            } else {
                add_beam_K(beams[e], k_nom);
            }
        }
        std::memcpy(K_base, K, sizeof(double) * ndof * ndof);
    };
    rebuild_K_base();

    int last_passed_W = 0;
    double disp[104];
    bool tight[162];

    int start_W = 20;
    if (fast_mode) {
        auto check_intact = [&](int W_test, double& out_max_util) -> bool {
            int L_load = W_test - 20;
            int q = L_load / 4;
            int r = L_load % 4;
            double car4 = 2.0 + q + (r >= 1 ? 1.0 : 0.0);
            double car3 = 2.0 + q + (r >= 2 ? 1.0 : 0.0);
            double car2 = 2.0 + q + (r >= 3 ? 1.0 : 0.0);
            double car1 = 2.0 + q;
            double ax[10] = {
                6.0, 6.0,
                0.5 * car1, 0.5 * car1,
                0.5 * car2, 0.5 * car2,
                0.5 * car3, 0.5 * car3,
                0.5 * car4, 0.5 * car4
            };
            out_max_util = 0.0;
            for (int p = 0; p < 22; ++p) {
                double rhs[104];
                std::memcpy(rhs, dead_rhs, sizeof(double) * ndof);
                for (int i = 0; i < 10; ++i) {
                    int tk = p - i;
                    if (tk >= 1 && tk <= 11) rhs[2 * (tk - 1) + 1] -= ax[i];
                }
                for (int ci = 0; ci < n_cables; ++ci) tight[cable_indices[ci]] = true;
                for (int iter = 0; iter < 200; ++iter) {
                    std::memcpy(K, K_base, sizeof(double) * ndof * ndof);
                    for (int ci = 0; ci < n_cables; ++ci) {
                        int e = cable_indices[ci];
                        if (tight[e]) add_beam_K(beams[e], (1.0 - 1e-8) * (beams[e].EA / beams[e].L));
                    }
                    if (!solve_spd_or_lu(ndof, K, rhs, disp)) { out_max_util = 1e9; return false; }
                    int worst_e = -1; double worst_viol = 0.0; int n_flipped = 0; bool bulk = (iter < 15);
                    for (int ci = 0; ci < n_cables; ++ci) {
                        int e = cable_indices[ci];
                        const Beam& b = beams[e];
                        double ux = (b.u >= 8) ? disp[2 * (b.u - 8)] : 0.0;
                        double uy = (b.u >= 8) ? disp[2 * (b.u - 8) + 1] : 0.0;
                        double vx = (b.v >= 8) ? disp[2 * (b.v - 8)] : 0.0;
                        double vy = (b.v >= 8) ? disp[2 * (b.v - 8) + 1] : 0.0;
                        double F = (b.EA / b.L) * ((vx - ux) * b.c + (vy - uy) * b.s);
                        if (tight[e] && F < -1e-7) {
                            if (bulk) { tight[e] = false; ++n_flipped; }
                            else if (-F > worst_viol) { worst_viol = -F; worst_e = e; }
                        } else if (!tight[e] && F > 1e-7) {
                            if (bulk) { tight[e] = true; ++n_flipped; }
                            else if (F > worst_viol) { worst_viol = F; worst_e = e; }
                        }
                    }
                    if (bulk) { if (n_flipped == 0) break; }
                    else { if (worst_e < 0) break; tight[worst_e] = !tight[worst_e]; }
                }
                for (int i = 0; i < ndof; ++i) {
                    double du = std::abs(disp[i]) / 1.00001;
                    if (du > out_max_util) out_max_util = du;
                }
                for (int e = 0; e < total_beams; ++e) {
                    const Beam& b = beams[e];
                    if (b.mat == 3 && !tight[e]) continue;
                    double ux = (b.u >= 8) ? disp[2 * (b.u - 8)] : 0.0;
                    double uy = (b.u >= 8) ? disp[2 * (b.u - 8) + 1] : 0.0;
                    double vx = (b.v >= 8) ? disp[2 * (b.v - 8)] : 0.0;
                    double vy = (b.v >= 8) ? disp[2 * (b.v - 8) + 1] : 0.0;
                    double F = (b.EA / b.L) * ((vx - ux) * b.c + (vy - uy) * b.s);
                    double ratio = 0.0;
                    if (F >= 0.0) ratio = F / (b.pull_lim * 1.00001);
                    else if (b.mat != 3) ratio = (-F) / (b.push_lim * 1.00001);
                    if (ratio > out_max_util) out_max_util = ratio;
                }
            }
            return out_max_util <= 1.0;
        };

        double u20 = 0.0;
        if (!check_intact(20, u20)) {
            res->continuous_first_fail = 20.0 / std::max(1.0, u20);
            start_W = 20;
        } else {
            int lo = 20, hi = max_train_cap;
            double u_lo = u20, u_hi = 0.0;
            if (check_intact(hi, u_hi)) {
                res->continuous_first_fail = hi / std::max(1e-6, u_hi);
                res->score = hi;
                res->max_ratio_at_pass = u_hi;
                return;
            }
            while (hi - lo > 1) {
                int mid = (lo + hi) / 2;
                double u_mid = 0.0;
                if (check_intact(mid, u_mid)) {
                    lo = mid; u_lo = u_mid;
                } else {
                    hi = mid; u_hi = u_mid;
                }
            }
            double denom = (u_hi - u_lo);
            double frac = (denom > 1e-9) ? ((1.0 - u_lo) / denom) : 0.0;
            res->continuous_first_fail = lo + std::max(0.0, std::min(1.0, frac));
            start_W = std::max(20, lo - 2);
            last_passed_W = start_W - 1;
        }
    }

    for (int W = start_W; W <= max_train_cap; ++W) {
        int L_load = W - 20;
        int q = L_load / 4;
        int r = L_load % 4;
        double car4 = 2.0 + q + (r >= 1 ? 1.0 : 0.0);
        double car3 = 2.0 + q + (r >= 2 ? 1.0 : 0.0);
        double car2 = 2.0 + q + (r >= 3 ? 1.0 : 0.0);
        double car1 = 2.0 + q;
        double ax[10] = {
            6.0, 6.0,
            0.5 * car1, 0.5 * car1,
            0.5 * car2, 0.5 * car2,
            0.5 * car3, 0.5 * car3,
            0.5 * car4, 0.5 * car4
        };

        double w_max_disp = 0.0;
        double w_max_ratio = 0.0;

        for (int p = 0; p < 22; ++p) {
            while (true) {
                double rhs[104];
                std::memcpy(rhs, dead_rhs, sizeof(double) * ndof);
                for (int i = 0; i < 10; ++i) {
                    int tk = p - i;
                    if (tk >= 1 && tk <= 11) {
                        rhs[2 * (tk - 1) + 1] -= ax[i];
                    }
                }

                // Active-set cable loop (starts from all unbroken cables tight)
                for (int ci = 0; ci < n_cables; ++ci) {
                    int e = cable_indices[ci];
                    tight[e] = !broken[e];
                }

                for (int iter = 0; iter < 200; ++iter) {
                    std::memcpy(K, K_base, sizeof(double) * ndof * ndof);
                    for (int ci = 0; ci < n_cables; ++ci) {
                        int e = cable_indices[ci];
                        if (tight[e]) {
                            add_beam_K(beams[e], (1.0 - 1e-8) * (beams[e].EA / beams[e].L));
                        }
                    }
                    if (!solve_spd_or_lu(ndof, K, rhs, disp)) {
                        res->score = last_passed_W;
                        res->fail_mode = 1;
                        res->fail_p = p;
                        return;
                    }

                    int worst_e = -1;
                    double worst_viol = 0.0;
                    int n_flipped = 0;
                    bool bulk = (iter < 15);

                    for (int ci = 0; ci < n_cables; ++ci) {
                        int e = cable_indices[ci];
                        if (broken[e]) continue;
                        const Beam& b = beams[e];
                        double ux = (b.u >= 8) ? disp[2 * (b.u - 8)] : 0.0;
                        double uy = (b.u >= 8) ? disp[2 * (b.u - 8) + 1] : 0.0;
                        double vx = (b.v >= 8) ? disp[2 * (b.v - 8)] : 0.0;
                        double vy = (b.v >= 8) ? disp[2 * (b.v - 8) + 1] : 0.0;
                        double dL = (vx - ux) * b.c + (vy - uy) * b.s;
                        double F = (b.EA / b.L) * dL;
                        if (tight[e] && F < -1e-7) {
                            if (bulk) { tight[e] = false; ++n_flipped; }
                            else if (-F > worst_viol) { worst_viol = -F; worst_e = e; }
                        } else if (!tight[e] && F > 1e-7) {
                            if (bulk) { tight[e] = true; ++n_flipped; }
                            else if (F > worst_viol) { worst_viol = F; worst_e = e; }
                        }
                    }
                    if (bulk) {
                        if (n_flipped == 0) break;
                    } else {
                        if (worst_e < 0) break;
                        tight[worst_e] = !tight[worst_e];
                    }
                }

                // 1. Check movement > 1.00001 m along either axis
                double step_disp = 0.0;
                for (int i = 0; i < ndof; ++i) {
                    double ad = std::abs(disp[i]);
                    if (ad > step_disp) step_disp = ad;
                }
                if (step_disp > 1.00001) {
                    res->score = last_passed_W;
                    res->fail_mode = (res->num_broken > 0) ? 3 : 1;
                    res->fail_p = p;
                    return;
                }

                // 2. Check overloaded beams
                int over_e = -1;
                double max_ratio = 0.0;
                double best_over = 1.00001;
                for (int e = 0; e < total_beams; ++e) {
                    if (broken[e]) continue;
                    const Beam& b = beams[e];
                    if (b.mat == 3 && !tight[e]) continue;
                    double ux = (b.u >= 8) ? disp[2 * (b.u - 8)] : 0.0;
                    double uy = (b.u >= 8) ? disp[2 * (b.u - 8) + 1] : 0.0;
                    double vx = (b.v >= 8) ? disp[2 * (b.v - 8)] : 0.0;
                    double vy = (b.v >= 8) ? disp[2 * (b.v - 8) + 1] : 0.0;
                    double dL = (vx - ux) * b.c + (vy - uy) * b.s;
                    double F = (b.EA / b.L) * dL;
                    double ratio = 0.0;
                    if (F >= 0.0) ratio = F / b.pull_lim;
                    else if (b.mat != 3) ratio = (-F) / b.push_lim;
                    if (ratio > max_ratio) max_ratio = ratio;
                    if (ratio > best_over) {
                        best_over = ratio;
                        over_e = e;
                    }
                }

                if (over_e < 0) {
                    if (step_disp > w_max_disp) w_max_disp = step_disp;
                    if (max_ratio > w_max_ratio) w_max_ratio = max_ratio;
                    break; // position p survived!
                }

                if (over_e < 12) {
                    if (res->first_broken == -1) res->first_broken = -2;
                    res->score = last_passed_W;
                    res->fail_mode = 2;
                    res->fail_p = p;
                    return;
                }

                // Break user beam over_e
                broken[over_e] = true;
                int ub_idx = over_e - 12;
                if (res->first_broken == -1) res->first_broken = ub_idx;
                if (broken_order_out && res->num_broken < 150) {
                    broken_order_out[res->num_broken] = ub_idx;
                }
                res->num_broken++;

                // Remove its dead weight
                double hw = 0.5 * beams[over_e].w_per_m * beams[over_e].L;
                if (beams[over_e].u >= 8) dead_rhs[2 * (beams[over_e].u - 8) + 1] += hw;
                if (beams[over_e].v >= 8) dead_rhs[2 * (beams[over_e].v - 8) + 1] += hw;
                rebuild_K_base();
            }
        }

        last_passed_W = W;
        res->max_disp_at_pass = w_max_disp;
        res->max_ratio_at_pass = w_max_ratio;
    }

    res->score = last_passed_W;
    res->fail_mode = 0;
}

void inspect_forces_at_W(
    int n_user,
    const double* user_xy,
    int n_beams,
    const int* beam_uv_mat,
    int W_target,
    double* out_max_pull,  // size 12 + n_beams
    double* out_max_push,  // size 12 + n_beams
    double* out_max_ratio, // size 12 + n_beams
    double* out_max_disp   // size 1
) {
    const int n_total_joints = 19 + n_user;
    double jx[60], jy[60];
    const double fixed_xy[8][2] = {
        {0, 0}, {48, 0}, {0, -4}, {48, -4}, {0, -8}, {48, -8}, {-12, 0}, {60, 0}
    };
    for (int i = 0; i < 8; ++i) { jx[i] = fixed_xy[i][0]; jy[i] = fixed_xy[i][1]; }
    for (int k = 1; k <= 11; ++k) { jx[7 + k] = 4.0 * k; jy[7 + k] = 0.0; }
    for (int i = 0; i < n_user; ++i) {
        jx[19 + i] = std::round(user_xy[2 * i] * 10.0) / 10.0;
        jy[19 + i] = std::round(user_xy[2 * i + 1] * 10.0) / 10.0;
    }

    const int total_beams = 12 + n_beams;
    Beam beams[162];
    const int track_nodes[13] = {0, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 1};
    for (int k = 0; k < 12; ++k) {
        Beam& b = beams[k];
        b.u = track_nodes[k]; b.v = track_nodes[k + 1]; b.mat = 0;
        b.L = 4.0; b.c = 1.0; b.s = 0.0;
        b.price_per_m = 0.0; b.w_per_m = 0.25; b.pull_lim = 150.0; b.push_lim = 150.0; b.EA = 80000.0;
    }
    int cable_indices[150]; int n_cables = 0;
    for (int i = 0; i < n_beams; ++i) {
        Beam& b = beams[12 + i];
        b.u = beam_uv_mat[3 * i]; b.v = beam_uv_mat[3 * i + 1]; b.mat = beam_uv_mat[3 * i + 2];
        double dx = jx[b.v] - jx[b.u], dy = jy[b.v] - jy[b.u];
        b.L = std::hypot(dx, dy); b.c = dx / b.L; b.s = dy / b.L;
        if (b.mat == 1) { b.price_per_m = 1.0; b.w_per_m = 0.05; b.pull_lim = 40.0; b.push_lim = std::min(40.0, 1000.0/(b.L*b.L)); b.EA = 10000.0; }
        else if (b.mat == 2) { b.price_per_m = 5.0; b.w_per_m = 0.10; b.pull_lim = 200.0; b.push_lim = std::min(200.0, 6000.0/(b.L*b.L)); b.EA = 80000.0; }
        else { b.price_per_m = 1.5; b.w_per_m = 0.02; b.pull_lim = 100.0; b.push_lim = 0.0; b.EA = 20000.0; cable_indices[n_cables++] = 12 + i; }
    }

    const int n_free = 11 + n_user;
    const int ndof = 2 * n_free;
    double K[104 * 104], K_base[104 * 104];
    auto add_beam_K = [&](const Beam& b, double k_val) {
        double kcc = k_val * b.c * b.c, kcs = k_val * b.c * b.s, kss = k_val * b.s * b.s;
        int iu = (b.u >= 8) ? 2 * (b.u - 8) : -1, iv = (b.v >= 8) ? 2 * (b.v - 8) : -1;
        if (iu >= 0) { K[iu*ndof+iu] += kcc; K[iu*ndof+iu+1] += kcs; K[(iu+1)*ndof+iu] += kcs; K[(iu+1)*ndof+iu+1] += kss; }
        if (iv >= 0) { K[iv*ndof+iv] += kcc; K[iv*ndof+iv+1] += kcs; K[(iv+1)*ndof+iv] += kcs; K[(iv+1)*ndof+iv+1] += kss; }
        if (iu >= 0 && iv >= 0) {
            K[iu*ndof+iv] -= kcc; K[iu*ndof+iv+1] -= kcs; K[(iu+1)*ndof+iv] -= kcs; K[(iu+1)*ndof+iv+1] -= kss;
            K[iv*ndof+iu] -= kcc; K[iv*ndof+iu+1] -= kcs; K[(iv+1)*ndof+iu] -= kcs; K[(iv+1)*ndof+iu+1] -= kss;
        }
    };
    std::memset(K, 0, sizeof(double) * ndof * ndof);
    double dead_rhs[104] = {0.0};
    for (int e = 0; e < total_beams; ++e) {
        double k_nom = beams[e].EA / beams[e].L;
        add_beam_K(beams[e], (beams[e].mat == 3) ? (1e-8 * k_nom) : k_nom);
        double hw = 0.5 * beams[e].w_per_m * beams[e].L;
        if (beams[e].u >= 8) dead_rhs[2 * (beams[e].u - 8) + 1] -= hw;
        if (beams[e].v >= 8) dead_rhs[2 * (beams[e].v - 8) + 1] -= hw;
        out_max_pull[e] = 0.0; out_max_push[e] = 0.0; out_max_ratio[e] = 0.0;
    }
    std::memcpy(K_base, K, sizeof(double) * ndof * ndof);
    *out_max_disp = 0.0;

    int L_load = W_target - 20;
    int q = L_load / 4, r = L_load % 4;
    double car4 = 2.0 + q + (r >= 1 ? 1.0 : 0.0), car3 = 2.0 + q + (r >= 2 ? 1.0 : 0.0);
    double car2 = 2.0 + q + (r >= 3 ? 1.0 : 0.0), car1 = 2.0 + q;
    double ax[10] = {6.0, 6.0, 0.5*car1, 0.5*car1, 0.5*car2, 0.5*car2, 0.5*car3, 0.5*car3, 0.5*car4, 0.5*car4};

    bool tight[162]; double disp[104];
    for (int p = 0; p < 22; ++p) {
        double rhs[104]; std::memcpy(rhs, dead_rhs, sizeof(double) * ndof);
        for (int i = 0; i < 10; ++i) {
            int tk = p - i;
            if (tk >= 1 && tk <= 11) rhs[2 * (tk - 1) + 1] -= ax[i];
        }
        for (int ci = 0; ci < n_cables; ++ci) tight[cable_indices[ci]] = true;
        for (int iter = 0; iter < 200; ++iter) {
            std::memcpy(K, K_base, sizeof(double) * ndof * ndof);
            for (int ci = 0; ci < n_cables; ++ci) {
                int e = cable_indices[ci];
                if (tight[e]) add_beam_K(beams[e], (1.0 - 1e-8) * (beams[e].EA / beams[e].L));
            }
            if (!solve_spd_or_lu(ndof, K, rhs, disp)) { *out_max_disp = 1e9; return; }
            int worst_e = -1; double worst_viol = 0.0; int n_flipped = 0; bool bulk = (iter < 15);
            for (int ci = 0; ci < n_cables; ++ci) {
                int e = cable_indices[ci]; const Beam& b = beams[e];
                double ux = (b.u >= 8) ? disp[2*(b.u-8)] : 0.0, uy = (b.u >= 8) ? disp[2*(b.u-8)+1] : 0.0;
                double vx = (b.v >= 8) ? disp[2*(b.v-8)] : 0.0, vy = (b.v >= 8) ? disp[2*(b.v-8)+1] : 0.0;
                double F = (b.EA / b.L) * ((vx - ux) * b.c + (vy - uy) * b.s);
                if (tight[e] && F < -1e-7) { if (bulk) { tight[e] = false; ++n_flipped; } else if (-F > worst_viol) { worst_viol = -F; worst_e = e; } }
                else if (!tight[e] && F > 1e-7) { if (bulk) { tight[e] = true; ++n_flipped; } else if (F > worst_viol) { worst_viol = F; worst_e = e; } }
            }
            if (bulk) { if (n_flipped == 0) break; } else { if (worst_e < 0) break; tight[worst_e] = !tight[worst_e]; }
        }
        for (int i = 0; i < ndof; ++i) *out_max_disp = std::max(*out_max_disp, std::abs(disp[i]));
        for (int e = 0; e < total_beams; ++e) {
            const Beam& b = beams[e];
            if (b.mat == 3 && !tight[e]) continue;
            double ux = (b.u >= 8) ? disp[2*(b.u-8)] : 0.0, uy = (b.u >= 8) ? disp[2*(b.u-8)+1] : 0.0;
            double vx = (b.v >= 8) ? disp[2*(b.v-8)] : 0.0, vy = (b.v >= 8) ? disp[2*(b.v-8)+1] : 0.0;
            double F = (b.EA / b.L) * ((vx - ux) * b.c + (vy - uy) * b.s);
            if (F >= 0.0) {
                out_max_pull[e] = std::max(out_max_pull[e], F);
                out_max_ratio[e] = std::max(out_max_ratio[e], F / b.pull_lim);
            } else if (b.mat != 3) {
                out_max_push[e] = std::max(out_max_push[e], -F);
                out_max_ratio[e] = std::max(out_max_ratio[e], (-F) / b.push_lim);
            }
        }
    }
}

} // extern "C"
