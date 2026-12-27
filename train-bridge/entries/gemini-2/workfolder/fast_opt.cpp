#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <iomanip>
#include <random>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>

enum MatType { TRACK = 0, WOOD = 1, STEEL = 2, CABLE = 3 };

struct Joint {
    std::string name;
    int xi, yi; // tenths of meter
    double x, y;
    bool fixed;
};

struct UserEdge {
    int j1, j2;
    MatType mat;
};

struct Beam {
    int j1, j2;
    MatType mat;
    int user_idx;
    double L, price_per_m, weight_per_m, pull_limit, push_limit, EA;
};

struct Bridge {
    std::vector<Joint> joints; // 0..12 T0..T12, 13..18 L1,R1,L2,R2,LB,RB, 19.. user
    std::vector<Beam> beams;   // 0..11 track, 12.. user
    double cost = 0.0;
};

bool cuts_quadrant(double x1, double y1, double x2, double y2, bool right_wall) {
    double ax = right_wall ? (x1 - 48.0) : (-x1);
    double bx = right_wall ? (x2 - 48.0) : (-x2);
    auto pos_interval = [](double a, double b, double& lo, double& hi) -> bool {
        const double eps = 1e-12;
        if (a <= eps && b <= eps) return false;
        if (a > eps && b > eps) { lo = 0.0; hi = 1.0; return true; }
        double t_zero = a / (a - b);
        if (a > eps) { lo = 0.0; hi = t_zero; }
        else { lo = t_zero; hi = 1.0; }
        return hi > lo + eps;
    };
    double lx, hx, ly, hy;
    if (!pos_interval(ax, bx, lx, hx)) return false;
    if (!pos_interval(-y1, -y2, ly, hy)) return false;
    double lo = std::max({0.0, lx, ly});
    double hi = std::min({1.0, hx, hy});
    return hi > lo + 1e-11;
}

Bridge make_base_joints() {
    Bridge b;
    auto add = [&](const std::string& nm, int xi, int yi, bool fx) {
        b.joints.push_back({nm, xi, yi, xi / 10.0, yi / 10.0, fx});
    };
    for (int i = 0; i <= 12; i++) add("T" + std::to_string(i), i * 40, 0, (i == 0 || i == 12));
    add("L1", 0, -40, true);
    add("R1", 480, -40, true);
    add("L2", 0, -80, true);
    add("R2", 480, -80, true);
    add("LB", -120, 0, true);
    add("RB", 600, 0, true);
    return b;
}

int add_user_joint(Bridge& b, const std::string& nm, double x, double y) {
    int xi = (int)std::llround(x * 10.0);
    int yi = (int)std::llround(y * 10.0);
    xi = std::max(-120, std::min(600, xi));
    yi = std::max(-120, std::min(160, yi));
    if (yi < 0) xi = std::max(0, std::min(480, xi));
    // Avoid collision
    while (true) {
        bool coll = false;
        for (const auto& j : b.joints) if (j.xi == xi && j.yi == yi) { coll = true; break; }
        if (!coll) break;
        if (yi < 160) yi += 1; else xi += 1;
    }
    int id = (int)b.joints.size();
    b.joints.push_back({nm, xi, yi, xi / 10.0, yi / 10.0, false});
    return id;
}

Beam make_beam(const Bridge& b, int j1, int j2, MatType mat, int uidx) {
    double L = std::hypot(b.joints[j2].x - b.joints[j1].x, b.joints[j2].y - b.joints[j1].y);
    Beam bm;
    bm.j1 = j1; bm.j2 = j2; bm.mat = mat; bm.user_idx = uidx; bm.L = L;
    if (mat == TRACK) {
        bm.price_per_m = 0.0; bm.weight_per_m = 0.25;
        bm.pull_limit = 150.0; bm.push_limit = 150.0; bm.EA = 80000.0;
    } else if (mat == WOOD) {
        bm.price_per_m = 1.0; bm.weight_per_m = 0.05;
        bm.pull_limit = 40.0; bm.push_limit = std::min(40.0, 1000.0 / (L * L)); bm.EA = 10000.0;
    } else if (mat == STEEL) {
        bm.price_per_m = 5.0; bm.weight_per_m = 0.10;
        bm.pull_limit = 200.0; bm.push_limit = std::min(200.0, 6000.0 / (L * L)); bm.EA = 80000.0;
    } else {
        bm.price_per_m = 1.5; bm.weight_per_m = 0.02;
        bm.pull_limit = 100.0; bm.push_limit = 0.0; bm.EA = 20000.0;
    }
    return bm;
}

bool finalize_bridge(Bridge& b, const std::vector<UserEdge>& uedges, bool check_foldup = true) {
    if (b.joints.size() - 19 > 40) return false;
    if (uedges.size() > 150) return false;
    for (size_t i = 19; i < b.joints.size(); i++) {
        int xi = b.joints[i].xi, yi = b.joints[i].yi;
        if (xi < -120 || xi > 600 || yi < -120 || yi > 160) return false;
        if (yi < 0 && (xi < 0 || xi > 480)) return false;
        for (size_t j = 0; j < i; j++) {
            if (b.joints[j].xi == xi && b.joints[j].yi == yi) return false;
        }
    }
    b.beams.clear();
    for (int i = 0; i < 12; i++) b.beams.push_back(make_beam(b, i, i + 1, TRACK, -1));
    b.cost = 0.0;
    std::vector<int> use(b.joints.size(), 0);
    for (size_t idx = 0; idx < uedges.size(); idx++) {
        int j1 = uedges[idx].j1, j2 = uedges[idx].j2;
        if (j1 == j2) return false;
        double x1 = b.joints[j1].x, y1 = b.joints[j1].y;
        double x2 = b.joints[j2].x, y2 = b.joints[j2].y;
        double L = std::hypot(x2 - x1, y2 - y1);
        if (L < 0.5 - 1e-9 || L > 30.0 + 1e-9) return false;
        if (cuts_quadrant(x1, y1, x2, y2, false) || cuts_quadrant(x1, y1, x2, y2, true)) return false;
        Beam bm = make_beam(b, j1, j2, uedges[idx].mat, (int)idx);
        b.cost += bm.price_per_m * bm.L;
        b.beams.push_back(bm);
        use[j1]++; use[j2]++;
    }
    if (b.cost > 800.000001) return false;
    for (size_t i = 19; i < b.joints.size(); i++) if (use[i] == 0) return false;

    if (check_foldup) {
        std::vector<int> dof_map(b.joints.size(), -1);
        int ndof = 0;
        for (size_t i = 0; i < b.joints.size(); i++) if (!b.joints[i].fixed) { dof_map[i] = ndof; ndof += 2; }
        std::vector<double> K(ndof * ndof, 0.0);
        for (const auto& bm : b.beams) {
            double c = (b.joints[bm.j2].x - b.joints[bm.j1].x) / bm.L;
            double s = (b.joints[bm.j2].y - b.joints[bm.j1].y) / bm.L;
            double k = bm.EA / bm.L;
            double g[4] = {-c, -s, c, s};
            int d1 = dof_map[bm.j1], d2 = dof_map[bm.j2];
            int dofs[4] = {d1, d1 >= 0 ? d1 + 1 : -1, d2, d2 >= 0 ? d2 + 1 : -1};
            for (int a = 0; a < 4; a++) if (dofs[a] >= 0)
                for (int bb = 0; bb < 4; bb++) if (dofs[bb] >= 0)
                    K[dofs[a] * ndof + dofs[bb]] += k * g[a] * g[bb];
        }
        double max_diag = 0.0;
        for (int i = 0; i < ndof; i++) max_diag = std::max(max_diag, K[i * ndof + i]);
        if (max_diag <= 0.0) return false;
        for (double& v : K) v /= max_diag;
        for (int col = 0; col < ndof; col++) {
            int piv = col;
            double best = std::abs(K[col * ndof + col]);
            for (int r = col + 1; r < ndof; r++) {
                double val = std::abs(K[r * ndof + col]);
                if (val > best) { best = val; piv = r; }
            }
            if (best < 1e-10) return false;
            if (piv != col) for (int c = col; c < ndof; c++) std::swap(K[col * ndof + c], K[piv * ndof + c]);
            double diag = K[col * ndof + col];
            for (int r = col + 1; r < ndof; r++) {
                double f = K[r * ndof + col] / diag;
                if (f != 0.0) for (int c = col + 1; c < ndof; c++) K[r * ndof + c] -= f * K[col * ndof + c];
            }
        }
    }
    return true;
}

bool solve_linear(int n, const double* A, const double* rhs, double* x, double* Lbuf) {
    for (int i = 0; i < n * n; i++) Lbuf[i] = A[i];
    bool chol_ok = true;
    for (int i = 0; i < n; i++) {
        int in = i * n;
        for (int j = 0; j < i; j++) {
            int jn = j * n;
            double sum = Lbuf[in + j];
            for (int k = 0; k < j; k++) sum -= Lbuf[in + k] * Lbuf[jn + k];
            Lbuf[in + j] = sum / Lbuf[jn + j];
        }
        double sum = Lbuf[in + i];
        for (int k = 0; k < i; k++) sum -= Lbuf[in + k] * Lbuf[in + k];
        if (sum <= 1e-18) { chol_ok = false; break; }
        Lbuf[in + i] = std::sqrt(sum);
    }
    if (chol_ok) {
        for (int i = 0; i < n; i++) {
            int in = i * n;
            double sum = rhs[i];
            for (int k = 0; k < i; k++) sum -= Lbuf[in + k] * x[k];
            x[i] = sum / Lbuf[in + i];
        }
        for (int i = n - 1; i >= 0; i--) {
            double sum = x[i];
            for (int k = i + 1; k < n; k++) sum -= Lbuf[k * n + i] * x[k];
            x[i] = sum / Lbuf[i * n + i];
        }
        return true;
    }
    std::vector<double> M(A, A + n * n);
    std::vector<double> b(rhs, rhs + n);
    for (int col = 0; col < n; col++) {
        int piv = col;
        double best = std::abs(M[col * n + col]);
        for (int r = col + 1; r < n; r++) {
            double v = std::abs(M[r * n + col]);
            if (v > best) { best = v; piv = r; }
        }
        if (best < 1e-30) return false;
        if (piv != col) {
            for (int c = col; c < n; c++) std::swap(M[col * n + c], M[piv * n + c]);
            std::swap(b[col], b[piv]);
        }
        double diag = M[col * n + col];
        for (int r = col + 1; r < n; r++) {
            double f = M[r * n + col] / diag;
            for (int c = col + 1; c < n; c++) M[r * n + c] -= f * M[col * n + c];
            b[r] -= f * b[col];
        }
    }
    for (int i = n - 1; i >= 0; i--) {
        double s = b[i];
        for (int c = i + 1; c < n; c++) s -= M[i * n + c] * x[c];
        x[i] = s / M[i * n + i];
    }
    return true;
}

struct EvalDiag {
    int score = 0;
    int first_break_beam = -1; // index in b.beams (0..11 track, 12.. user)
    double first_break_force = 0.0; // signed force (+pull, -push)
    int stiff_bottleneck_beam = -1; // beam with largest strain energy if movement > 1m
    std::vector<double> peak_ratio; // peak ratio across last surviving W
    std::vector<double> signed_at_peak;
};

EvalDiag evaluate(const Bridge& b, bool exact_step_by_step) {
    EvalDiag ed;
    int nj = (int)b.joints.size();
    int nb = (int)b.beams.size();
    ed.peak_ratio.assign(nb, 0.0);
    ed.signed_at_peak.assign(nb, 0.0);

    std::vector<int> dof_map(nj, -1);
    int ndof = 0;
    for (int i = 0; i < nj; i++) if (!b.joints[i].fixed) { dof_map[i] = ndof; ndof += 2; }

    struct PB { int d1x, d1y, d2x, d2y; double c, s, k, w_half; };
    std::vector<PB> pb(nb);
    std::vector<int> cables;
    for (int e = 0; e < nb; e++) {
        const auto& bm = b.beams[e];
        int d1 = dof_map[bm.j1], d2 = dof_map[bm.j2];
        pb[e] = {d1, d1 >= 0 ? d1 + 1 : -1, d2, d2 >= 0 ? d2 + 1 : -1,
                 (b.joints[bm.j2].x - b.joints[bm.j1].x) / bm.L,
                 (b.joints[bm.j2].y - b.joints[bm.j1].y) / bm.L,
                 bm.EA / bm.L, 0.5 * bm.weight_per_m * bm.L};
        if (bm.mat == CABLE) cables.push_back(e);
    }

    std::vector<uint8_t> broken(nb, 0), tight(nb, 1);
    int broken_cnt = 0;
    std::vector<double> K(ndof * ndof), Lbuf(ndof * ndof), rhs(ndof), u(ndof);
    std::vector<double> cur_peak(nb, 0.0), cur_signed(nb, 0.0);

    auto solve_state = [&](const double axle_loads[13]) -> bool {
        for (int c : cables) if (!broken[c]) tight[c] = 1;
        std::fill(rhs.begin(), rhs.end(), 0.0);
        for (int e = 0; e < nb; e++) {
            if (broken[e]) continue;
            if (pb[e].d1y >= 0) rhs[pb[e].d1y] -= pb[e].w_half;
            if (pb[e].d2y >= 0) rhs[pb[e].d2y] -= pb[e].w_half;
        }
        for (int t = 1; t <= 11; t++) if (axle_loads[t] != 0.0) rhs[dof_map[t] + 1] -= axle_loads[t];

        for (int iter = 0; iter < 150; iter++) {
            std::fill(K.begin(), K.end(), 0.0);
            for (int e = 0; e < nb; e++) {
                double k = pb[e].k;
                if (broken[e] || (b.beams[e].mat == CABLE && !tight[e])) k *= 1e-8;
                double c = pb[e].c, s = pb[e].s;
                double g[4] = {-c, -s, c, s};
                int dofs[4] = {pb[e].d1x, pb[e].d1y, pb[e].d2x, pb[e].d2y};
                for (int a = 0; a < 4; a++) if (dofs[a] >= 0) {
                    int row = dofs[a] * ndof;
                    double ga = k * g[a];
                    for (int bb = 0; bb < 4; bb++) if (dofs[bb] >= 0) K[row + dofs[bb]] += ga * g[bb];
                }
            }
            if (!solve_linear(ndof, K.data(), rhs.data(), u.data(), Lbuf.data())) {
                std::fill(u.begin(), u.end(), 1e9);
                return false;
            }
            if (cables.empty()) break;
            bool changed = false;
            int worst_c = -1; double worst_v = 0.0;
            for (int c : cables) {
                if (broken[c]) continue;
                double u1x = pb[c].d1x >= 0 ? u[pb[c].d1x] : 0.0;
                double u1y = pb[c].d1y >= 0 ? u[pb[c].d1y] : 0.0;
                double u2x = pb[c].d2x >= 0 ? u[pb[c].d2x] : 0.0;
                double u2y = pb[c].d2y >= 0 ? u[pb[c].d2y] : 0.0;
                double vf = pb[c].k * (pb[c].c * (u2x - u1x) + pb[c].s * (u2y - u1y));
                if (tight[c] && vf < -1e-7) {
                    if (iter < 15) { tight[c] = 0; changed = true; }
                    else if (-vf > worst_v) { worst_v = -vf; worst_c = c; }
                } else if (!tight[c] && vf > 1e-7) {
                    if (iter < 15) { tight[c] = 1; changed = true; }
                    else if (vf > worst_v) { worst_v = vf; worst_c = c; }
                }
            }
            if (iter >= 15 && worst_c >= 0) { tight[worst_c] = !tight[worst_c]; changed = true; }
            if (!changed) break;
        }
        return true;
    };

    int W = 20;
    int last_safe_W = 19;
    while (W <= 2000) {
        int extra = W - 20;
        double c1 = 2.0 + (extra + 0) / 4;
        double c2 = 2.0 + (extra + 1) / 4;
        double c3 = 2.0 + (extra + 2) / 4;
        double c4 = 2.0 + (extra + 3) / 4;
        double axles[10] = {6.0, 6.0, c1 * 0.5, c1 * 0.5, c2 * 0.5, c2 * 0.5, c3 * 0.5, c3 * 0.5, c4 * 0.5, c4 * 0.5};

        std::fill(cur_peak.begin(), cur_peak.end(), 0.0);
        double max_r_this_W = 0.0;
        double max_d_this_W = 0.0;
        bool collapsed = false;
        bool broke_any_this_W = false;

        for (int step = 0; step < 22 && !collapsed; step++) {
            double axle_loads[13] = {0};
            for (int a = 0; a < 10; a++) {
                int pos = step - a;
                if (pos >= 0 && pos <= 12) axle_loads[pos] += axles[a];
            }
            while (true) {
                solve_state(axle_loads);
                double max_disp = 0.0;
                for (int i = 0; i < ndof; i++) max_disp = std::max(max_disp, std::abs(u[i]));
                max_d_this_W = std::max(max_d_this_W, max_disp);
                if (max_disp > 1.00001) {
                    if (ed.first_break_beam < 0 && ed.stiff_bottleneck_beam < 0) {
                        double best_se = -1.0;
                        for (int e = 0; e < nb; e++) {
                            if (broken[e]) continue;
                            if (b.beams[e].mat == CABLE && !tight[e]) continue;
                            double u1x = pb[e].d1x >= 0 ? u[pb[e].d1x] : 0.0;
                            double u1y = pb[e].d1y >= 0 ? u[pb[e].d1y] : 0.0;
                            double u2x = pb[e].d2x >= 0 ? u[pb[e].d2x] : 0.0;
                            double u2y = pb[e].d2y >= 0 ? u[pb[e].d2y] : 0.0;
                            double dL = pb[e].c * (u2x - u1x) + pb[e].s * (u2y - u1y);
                            double se = pb[e].k * dL * dL;
                            if (se > best_se && e >= 12) { best_se = se; ed.stiff_bottleneck_beam = e; }
                        }
                    }
                    collapsed = true;
                    break;
                }
                int worst_e = -1;
                double worst_ratio = 1.00001;
                double worst_force = 0.0;
                for (int e = 0; e < nb; e++) {
                    if (broken[e]) continue;
                    if (b.beams[e].mat == CABLE && !tight[e]) continue;
                    double u1x = pb[e].d1x >= 0 ? u[pb[e].d1x] : 0.0;
                    double u1y = pb[e].d1y >= 0 ? u[pb[e].d1y] : 0.0;
                    double u2x = pb[e].d2x >= 0 ? u[pb[e].d2x] : 0.0;
                    double u2y = pb[e].d2y >= 0 ? u[pb[e].d2y] : 0.0;
                    double dL = pb[e].c * (u2x - u1x) + pb[e].s * (u2y - u1y);
                    double force = pb[e].k * dL;
                    double ratio = (force >= 0.0) ? (force / b.beams[e].pull_limit) : ((-force) / b.beams[e].push_limit);
                    if (ratio > cur_peak[e]) { cur_peak[e] = ratio; cur_signed[e] = force; }
                    max_r_this_W = std::max(max_r_this_W, ratio);
                    if (ratio > worst_ratio) { worst_ratio = ratio; worst_e = e; worst_force = force; }
                }
                if (worst_e < 0) break;

                // If we jumped > 1 ton and hit our first break/overload, rewind to last_safe_W + 1 with step=1!
                if (!exact_step_by_step && broken_cnt == 0 && W > last_safe_W + 1) {
                    W = last_safe_W + 1;
                    exact_step_by_step = true;
                    goto restart_W;
                }

                broke_any_this_W = true;
                broken[worst_e] = 1;
                broken_cnt++;
                if (ed.first_break_beam < 0) {
                    ed.first_break_beam = worst_e;
                    ed.first_break_force = worst_force;
                }
                if (b.beams[worst_e].mat == TRACK) {
                    collapsed = true;
                    break;
                }
            }
        }

        if (collapsed) {
            if (!exact_step_by_step && broken_cnt == 0 && W > last_safe_W + 1) {
                ed.first_break_beam = -1;
                ed.stiff_bottleneck_beam = -1;
                W = last_safe_W + 1;
                exact_step_by_step = true;
                goto restart_W;
            }
            break;
        }

        ed.score = (W == 20 && last_safe_W == 19) ? 20 : W;
        last_safe_W = W;
        ed.peak_ratio = cur_peak;
        ed.signed_at_peak = cur_signed;

        if (exact_step_by_step || broken_cnt > 0 || broke_any_this_W) {
            W += 1;
        } else {
            double m = std::max(max_r_this_W, max_d_this_W);
            int stepW = 1;
            if (m < 0.45) stepW = 48;
            else if (m < 0.70) stepW = 24;
            else if (m < 0.85) stepW = 12;
            else if (m < 0.94) stepW = 4;
            else stepW = 1;
            if (W < 2000 && W + stepW > 2000) stepW = 2000 - W;
            W += stepW;
        }
        continue;
        restart_W:;
    }
    if (last_safe_W < 20) ed.score = 0;
    else ed.score = last_safe_W;
    return ed;
}

void save_json(const Bridge& b, const std::string& fname) {
    std::ofstream ofs(fname);
    ofs << std::fixed << std::setprecision(1);
    ofs << "{\"joints\": {";
    for (size_t i = 19; i < b.joints.size(); i++) {
        if (i > 19) ofs << ", ";
        ofs << "\"" << b.joints[i].name << "\": [" << b.joints[i].x << ", " << b.joints[i].y << "]";
    }
    ofs << "}, \"beams\": [";
    for (size_t i = 12; i < b.beams.size(); i++) {
        if (i > 12) ofs << ", ";
        std::string ms = (b.beams[i].mat == WOOD) ? "wood" : (b.beams[i].mat == STEEL ? "steel" : "cable");
        ofs << "[\"" << b.joints[b.beams[i].j1].name << "\", \"" << b.joints[b.beams[i].j2].name << "\", \"" << ms << "\"]";
    }
    ofs << "]}\n";
}

// Smart Greedy + Prune-and-Reallocate Beam Sizer on a fixed joint layout & initial skeleton!
std::pair<int, std::vector<UserEdge>> optimize_beams(Bridge& base_joints, std::vector<UserEdge> edges, bool allow_cable_swap = true) {
    Bridge b = base_joints;
    if (!finalize_bridge(b, edges)) return {-1, edges};
    EvalDiag best_ed = evaluate(b, false);
    int best_score = best_ed.score;
    auto best_edges = edges;

    for (int iter = 0; iter < 140; iter++) {
        b = base_joints;
        if (!finalize_bridge(b, edges)) break;
        EvalDiag ed = evaluate(b, false);
        if (ed.score > best_score) {
            best_score = ed.score;
            best_edges = edges;
        }
        if (ed.score >= 2000) break;

        int target_beam = ed.first_break_beam;
        double target_force = ed.first_break_force;
        if (target_beam < 0) target_beam = ed.stiff_bottleneck_beam;
        if (target_beam < 0) break;

        double rem_budget = 800.0 - b.cost;
        bool improved = false;

        int j1 = b.beams[target_beam].j1;
        int j2 = b.beams[target_beam].j2;
        double L = b.beams[target_beam].L;

        // Build candidate single-step modifications
        struct CandMod {
            std::vector<UserEdge> ne;
        };
        std::vector<CandMod> cands;

        if (target_beam < 12) {
            // A TRACK PIECE broke! Add parallel steel (or wood/cable) across (j1, j2)!
            if (edges.size() < 150) {
                if (rem_budget >= 5.0 * L) { auto ne = edges; ne.push_back({j1, j2, STEEL}); cands.push_back({ne}); }
                if (target_force > 0 && rem_budget >= 1.5 * L) { auto ne = edges; ne.push_back({j1, j2, CABLE}); cands.push_back({ne}); }
                if (rem_budget >= 1.0 * L) { auto ne = edges; ne.push_back({j1, j2, WOOD}); cands.push_back({ne}); }
            }
        } else {
            int uidx = target_beam - 12;
            MatType cur_m = edges[uidx].mat;
            if (target_force > 0.0) {
                // Tension failure!
                if (allow_cable_swap && cur_m == WOOD && rem_budget >= 0.5 * L) {
                    auto ne = edges; ne[uidx].mat = CABLE; cands.push_back({ne});
                }
                if (cur_m != STEEL && rem_budget >= (5.0 - b.beams[target_beam].price_per_m) * L) {
                    auto ne = edges; ne[uidx].mat = STEEL; cands.push_back({ne});
                }
                if (edges.size() < 150) {
                    if (allow_cable_swap && rem_budget >= 1.5 * L) { auto ne = edges; ne.push_back({j1, j2, CABLE}); cands.push_back({ne}); }
                    if (rem_budget >= 1.0 * L) { auto ne = edges; ne.push_back({j1, j2, WOOD}); cands.push_back({ne}); }
                    if (rem_budget >= 5.0 * L) { auto ne = edges; ne.push_back({j1, j2, STEEL}); cands.push_back({ne}); }
                }
            } else {
                // Compression (or stiffness) failure!
                if (cur_m == WOOD && rem_budget >= 4.0 * L) {
                    auto ne = edges; ne[uidx].mat = STEEL; cands.push_back({ne});
                }
                if (edges.size() < 150) {
                    if (rem_budget >= 1.0 * L) { auto ne = edges; ne.push_back({j1, j2, WOOD}); cands.push_back({ne}); }
                    if (rem_budget >= 5.0 * L) { auto ne = edges; ne.push_back({j1, j2, STEEL}); cands.push_back({ne}); }
                }
            }
        }

        // Pick best efficiency candidate (or highest score if near budget)
        int best_c = -1;
        double best_metric = -1e18;
        for (size_t c = 0; c < cands.size(); c++) {
            Bridge tb = base_joints;
            if (!finalize_bridge(tb, cands[c].ne)) continue;
            // Fast Pick: prefer steel upgrade on short heavy compression, cable on pure tension, wood on incremental!
            EvalDiag ted = evaluate(tb, false);
            double dc = std::max(0.5, tb.cost - b.cost);
            int ds = ted.score - ed.score;
            // Notice: sometimes 1 single beam doesn't raise score yet because its symmetric partner on the right breaks at the same W!
            // If ds == 0, check if the broken beam moved to a DIFFERENT joint pair!
            bool moved = (ted.first_break_beam >= 0) &&
                         !(tb.beams[ted.first_break_beam].j1 == j1 && tb.beams[ted.first_break_beam].j2 == j2);
            double metric = (ds > 0) ? (1000.0 + ds / dc * 10.0 + ted.score * 0.01) : (moved ? (100.0 - dc) : (-1000.0 - dc));
            if (metric > best_metric) {
                best_metric = metric;
                best_c = (int)c;
            }
        }

        if (best_c >= 0 && best_metric > -500.0) {
            edges = cands[best_c].ne;
            improved = true;
        } else {
            // Budget tight! Try pruning/downgrading under-utilized beams to free coins!
            bool freed = false;
            // Sort user beams by lowest peak_ratio among expensive beams
            std::vector<int> order;
            for (size_t u = 0; u < edges.size(); u++) order.push_back((int)u);
            std::sort(order.begin(), order.end(), [&](int a, int bb) {
                return ed.peak_ratio[a + 12] < ed.peak_ratio[bb + 12];
            });

            // Count multiplicities per pair
            auto pair_cnt = [&](int u) {
                int cnt = 0;
                for (const auto& e : edges)
                    if ((e.j1 == edges[u].j1 && e.j2 == edges[u].j2) || (e.j1 == edges[u].j2 && e.j2 == edges[u].j1)) cnt++;
                return cnt;
            };

            for (int u : order) {
                double pr = ed.peak_ratio[u + 12];
                if (edges[u].mat == STEEL && pr < 0.35) {
                    auto ne = edges;
                    ne[u].mat = (ed.signed_at_peak[u + 12] > 0 && allow_cable_swap) ? CABLE : WOOD;
                    Bridge tb = base_joints;
                    if (finalize_bridge(tb, ne)) {
                        EvalDiag ted = evaluate(tb, false);
                        if (ted.score >= ed.score - 5) { edges = ne; freed = true; break; }
                    }
                } else if (pair_cnt(u) >= 2 && pr < 0.42) {
                    auto ne = edges;
                    ne.erase(ne.begin() + u);
                    Bridge tb = base_joints;
                    if (finalize_bridge(tb, ne)) {
                        EvalDiag ted = evaluate(tb, false);
                        if (ted.score >= ed.score - 5) { edges = ne; freed = true; break; }
                    }
                }
            }
            if (!freed) break;
        }
        (void)improved;
    }

    // Final verify with exact step-by-step
    Bridge vb = base_joints;
    if (finalize_bridge(vb, best_edges)) {
        EvalDiag ved = evaluate(vb, true);
        best_score = ved.score;
    }
    return {best_score, best_edges};
}

// ==================== TOPOLOGY GENERATORS ====================

// Family 1: Double-Rib Curved Truss Arch (Bottom rib from L2..R2, Top rib from T0 or L1..T12 or R1)
void build_double_rib_arch(double y_bot_mid, double y_top_mid, bool top_from_L1, double shape_p, Bridge& b, std::vector<UserEdge>& edges) {
    b = make_base_joints();
    edges.clear();
    int L2 = 15, R2 = 16, L1 = 13, R1 = 14, T0 = 0, T12 = 12;
    int top_L = top_from_L1 ? L1 : T0;
    int top_R = top_from_L1 ? R1 : T12;
    double y_top_base = top_from_L1 ? -4.0 : 0.0;

    std::vector<int> B(13), U(13);
    B[0] = L2; B[12] = R2;
    U[0] = top_L; U[12] = top_R;
    for (int k = 1; k <= 11; k++) {
        double x = 4.0 * k;
        double u = std::abs(x - 24.0) / 24.0;
        double prof = std::pow(u, shape_p);
        double yb = y_bot_mid - (y_bot_mid - (-8.0)) * prof;
        double yt = y_top_mid - (y_top_mid - y_top_base) * prof;
        if (std::abs(yb) < 0.6) yb = (yb <= 0 ? -0.6 : 0.6);
        if (std::abs(yt) < 0.6) yt = 0.7;
        if (yt - yb < 1.8) yt = yb + 1.8;
        B[k] = add_user_joint(b, "B" + std::to_string(k), x, yb);
        U[k] = add_user_joint(b, "U" + std::to_string(k), x, yt);
    }

    // Both arch chords start as wood or steel (let's put steel on bottom rib, wood on top rib so optimizer puts steel only where needed!)
    for (int k = 0; k < 12; k++) {
        edges.push_back({B[k], B[k + 1], STEEL});
        edges.push_back({U[k], U[k + 1], WOOD});
    }
    // Web between B and U + connection to Track T_k!
    for (int k = 1; k <= 11; k++) {
        edges.push_back({B[k], U[k], WOOD});
        // Connect T_k to nearest rib(s)
        double yb = b.joints[B[k]].y;
        double yt = b.joints[U[k]].y;
        if (std::abs(yb) <= 6.5) edges.push_back({k, B[k], yb > 0.5 ? CABLE : WOOD});
        else edges.push_back({k, B[k], CABLE});
        if (yb < 0.0 && yt > 0.0) {
            // Track sits right between B[k] and U[k]! Connect T_k to U[k] too!
            edges.push_back({k, U[k], WOOD});
        }
    }
    // Truss diagonals between ribs
    for (int k = 0; k < 12; k++) {
        double d1 = std::hypot(b.joints[U[k+1]].x - b.joints[B[k]].x, b.joints[U[k+1]].y - b.joints[B[k]].y);
        double d2 = std::hypot(b.joints[B[k+1]].x - b.joints[U[k]].x, b.joints[B[k+1]].y - b.joints[U[k]].y);
        if (d1 <= d2) edges.push_back({B[k], U[k + 1], WOOD});
        else edges.push_back({U[k], B[k + 1], WOOD});
    }
    // Connect quarter-span track shear into arch
    edges.push_back({T0, B[1], WOOD});
    edges.push_back({T12, B[11], WOOD});
}

// Family 2: Crossing Arch + Pinch-Point Eliminator Chords + Mid-Web K-Joints!
void build_pinchfree_crossing_arch(double y_top, double y_wing, double shape_p, Bridge& b, std::vector<UserEdge>& edges) {
    b = make_base_joints();
    edges.clear();
    int L2 = 15, R2 = 16, L1 = 13, R1 = 14, T0 = 0, T12 = 12;
    std::vector<int> A(13);
    A[0] = L2; A[12] = R2;
    for (int k = 1; k <= 11; k++) {
        double x = 4.0 * k;
        double u = std::abs(x - 24.0) / 24.0;
        double ya = y_top - (y_top - (-8.0)) * std::pow(u, shape_p);
        if (std::abs(ya) < 0.7) ya = (ya < 0 ? -0.7 : 0.7);
        A[k] = add_user_joint(b, "A" + std::to_string(k), x, ya);
    }
    // Main arch rib
    for (int k = 0; k < 12; k++) edges.push_back({A[k], A[k + 1], STEEL});

    // Anchor A1 to L1 and A11 to R1! (4m horizontal strut into rock wall!)
    edges.push_back({L1, A[1], WOOD});
    edges.push_back({R1, A[11], WOOD});

    // Wing stiffening chords over the quarter-span pinch points (k=1,2,3 and k=9,10,11)
    if (y_wing > 0.5) {
        int W1 = add_user_joint(b, "W1", 4.0, y_wing * 0.65);
        int W2 = add_user_joint(b, "W2", 8.0, y_wing * 0.95);
        int W3 = add_user_joint(b, "W3", 12.0, std::max(y_wing, b.joints[A[3]].y + 2.2));
        int W11 = add_user_joint(b, "W11", 44.0, y_wing * 0.65);
        int W10 = add_user_joint(b, "W10", 40.0, y_wing * 0.95);
        int W9 = add_user_joint(b, "W9", 36.0, std::max(y_wing, b.joints[A[9]].y + 2.2));

        // Upper stiffening chain T0 - W1 - W2 - W3 - A4 and A8 - W9 - W10 - W11 - T12
        edges.push_back({T0, W1, WOOD}); edges.push_back({W1, W2, WOOD});
        edges.push_back({W2, W3, WOOD}); edges.push_back({W3, A[4], WOOD});
        edges.push_back({T12, W11, WOOD}); edges.push_back({W11, W10, WOOD});
        edges.push_back({W10, W9, WOOD}); edges.push_back({W9, A[8], WOOD});

        // Verticals & diagonals from W to Track
        edges.push_back({W1, 1, WOOD}); edges.push_back({W2, 2, WOOD}); edges.push_back({W3, 3, WOOD});
        edges.push_back({W1, 2, WOOD}); edges.push_back({W2, 3, WOOD}); edges.push_back({W3, 4, WOOD});
        edges.push_back({W11, 11, WOOD}); edges.push_back({W10, 10, WOOD}); edges.push_back({W9, 9, WOOD});
        edges.push_back({W11, 10, WOOD}); edges.push_back({W10, 9, WOOD}); edges.push_back({W9, 8, WOOD});
    }

    // Mid-web K-joints wherever |y_A| > 5.8m!
    std::vector<int> M(12, -1);
    for (int k = 1; k <= 11; k++) {
        double ya = b.joints[A[k]].y;
        if (ya > 5.8) {
            M[k] = add_user_joint(b, "M" + std::to_string(k), 4.0 * k, ya * 0.5);
            edges.push_back({k, M[k], WOOD});
            edges.push_back({M[k], A[k], WOOD});
        } else {
            edges.push_back({k, A[k], WOOD});
        }
    }

    // Web diagonals between A (or M) and Track
    edges.push_back({T0, A[1], WOOD});
    edges.push_back({T12, A[11], WOOD});
    for (int k = 1; k <= 10; k++) {
        if (M[k] >= 0 && M[k + 1] >= 0) {
            edges.push_back({M[k], k + 1, WOOD});
            edges.push_back({M[k], A[k + 1], WOOD});
            edges.push_back({M[k], M[k + 1], WOOD});
        } else if (M[k + 1] >= 0) {
            edges.push_back({k, M[k + 1], WOOD});
            edges.push_back({A[k], M[k + 1], WOOD});
        } else if (M[k] >= 0) {
            edges.push_back({M[k], k + 1, WOOD});
            edges.push_back({M[k], A[k + 1], WOOD});
        } else {
            double d1 = std::hypot(b.joints[k + 1].x - b.joints[A[k]].x, b.joints[k + 1].y - b.joints[A[k]].y);
            double d2 = std::hypot(b.joints[A[k + 1]].x - b.joints[k].x, b.joints[A[k + 1]].y - b.joints[k].y);
            if (d1 <= d2) edges.push_back({A[k], k + 1, WOOD});
            else edges.push_back({k, A[k + 1], WOOD});
        }
    }
}

// Family 3: Three-Chord Arch-Spandrel System (Upper Arch T0..T12 + Full Sub-Arch L2..R2 sharing FREE Track T0..T12!)
void build_dual_arch_around_track(double y_upper, double y_lower, Bridge& b, std::vector<UserEdge>& edges) {
    b = make_base_joints();
    edges.clear();
    int L2 = 15, R2 = 16, L1 = 13, R1 = 14, T0 = 0, T12 = 12;
    std::vector<int> U(13), B(13);
    U[0] = T0; U[12] = T12;
    B[0] = L2; B[12] = R2;
    for (int k = 1; k <= 11; k++) {
        double x = 4.0 * k;
        double u = (x - 24.0) / 24.0;
        double yu = y_upper * (1.0 - u * u);
        if (yu < 1.2) yu = 1.2;
        double yb = y_lower - (y_lower - (-8.0)) * (u * u);
        if (yb > -1.0) yb = -1.0;
        U[k] = add_user_joint(b, "U" + std::to_string(k), x, yu);
        B[k] = add_user_joint(b, "B" + std::to_string(k), x, yb);
    }
    for (int k = 0; k < 12; k++) {
        edges.push_back({U[k], U[k + 1], STEEL});
        edges.push_back({B[k], B[k + 1], STEEL});
    }
    edges.push_back({L1, B[1], WOOD});
    edges.push_back({R1, B[11], WOOD});
    for (int k = 1; k <= 11; k++) {
        edges.push_back({k, U[k], CABLE});
        edges.push_back({k, B[k], WOOD});
    }
    for (int k = 1; k <= 10; k++) {
        if (k <= 5) {
            edges.push_back({U[k], k + 1, CABLE});
            edges.push_back({B[k], k + 1, WOOD});
        } else {
            edges.push_back({k, U[k + 1], CABLE});
            edges.push_back({k, B[k + 1], WOOD});
        }
    }
}

// Family 4: Sub-Deck Arch-Truss (Below deck from L2..R2 + middle chord from L1..R1 + Free Track as top tension/compression chord!)
void build_subdeck_truss_arch(double y_mid_arch, Bridge& b, std::vector<UserEdge>& edges) {
    b = make_base_joints();
    edges.clear();
    int L2 = 15, R2 = 16, L1 = 13, R1 = 14, T0 = 0, T12 = 12;
    std::vector<int> B(13);
    B[0] = L2; B[12] = R2;
    for (int k = 1; k <= 11; k++) {
        double x = 4.0 * k;
        double u = (x - 24.0) / 24.0;
        double yb = y_mid_arch - (y_mid_arch - (-8.0)) * (u * u);
        B[k] = add_user_joint(b, "B" + std::to_string(k), x, yb);
    }
    for (int k = 0; k < 12; k++) edges.push_back({B[k], B[k + 1], STEEL});
    // Mid-posts on outer quarters where |yb| > 5.2
    std::vector<int> M(12, -1);
    for (int k = 1; k <= 11; k++) {
        double yb = b.joints[B[k]].y;
        if (yb < -5.2) {
            M[k] = add_user_joint(b, "M" + std::to_string(k), 4.0 * k, yb * 0.5);
            edges.push_back({B[k], M[k], WOOD});
            edges.push_back({M[k], k, WOOD});
        } else {
            edges.push_back({B[k], k, WOOD});
        }
    }
    edges.push_back({L1, M[1] >= 0 ? M[1] : B[1], WOOD});
    edges.push_back({R1, M[11] >= 0 ? M[11] : B[11], WOOD});
    edges.push_back({T0, M[1] >= 0 ? M[1] : B[1], WOOD});
    edges.push_back({T12, M[11] >= 0 ? M[11] : B[11], WOOD});
    for (int k = 1; k <= 10; k++) {
        int lk = M[k] >= 0 ? M[k] : B[k];
        int rk = M[k + 1] >= 0 ? M[k + 1] : B[k + 1];
        if (M[k] >= 0) edges.push_back({M[k], B[k + 1], WOOD});
        if (M[k + 1] >= 0) edges.push_back({B[k], M[k + 1], WOOD});
        if (k <= 5) edges.push_back({lk, k + 1, WOOD});
        else edges.push_back({k, rk, WOOD});
    }
}

int main() {
    struct Job {
        std::string desc;
        Bridge b;
        std::vector<UserEdge> edges;
        bool allow_cable;
    };
    std::vector<Job> jobs;

    // Sweep Family 1: Double-Rib Curved Truss Arch
    for (double y_bot : {2.0, 4.0, 6.0, 8.0, 10.0}) {
        for (double depth : {3.2, 4.2, 5.0}) {
            for (bool fromL1 : {true, false}) {
                for (double p : {1.8, 2.0, 2.2}) {
                    if (y_bot + depth > 16.0) continue;
                    Job jb;
                    jb.desc = "DoubleRib yb=" + std::to_string(y_bot).substr(0,4) + " d=" + std::to_string(depth).substr(0,3) +
                              (fromL1 ? " L1" : " T0") + " p=" + std::to_string(p).substr(0,3);
                    build_double_rib_arch(y_bot, y_bot + depth, fromL1, p, jb.b, jb.edges);
                    jb.allow_cable = true;
                    jobs.push_back(std::move(jb));
                }
            }
        }
    }

    // Sweep Family 2: Pinch-Free Crossing Arch
    for (double yt : {4.5, 5.5, 6.5, 8.0, 9.5, 11.0}) {
        for (double yw : {0.0, 3.2, 4.2}) {
            for (double p : {1.8, 2.0, 2.2}) {
                Job jb;
                jb.desc = "PinchFree yt=" + std::to_string(yt).substr(0,4) + " yw=" + std::to_string(yw).substr(0,3) + " p=" + std::to_string(p).substr(0,3);
                build_pinchfree_crossing_arch(yt, yw, p, jb.b, jb.edges);
                jb.allow_cable = false; // Rigid wood/steel web
                jobs.push_back(std::move(jb));
                Job jb2 = jb;
                jb2.desc += "+cab";
                jb2.allow_cable = true;
                jobs.push_back(std::move(jb2));
            }
        }
    }

    // Sweep Family 3: Dual Arch Around Track
    for (double yu : {5.0, 7.0, 9.0}) {
        for (double yl : {-3.5, -2.5, -1.8}) {
            Job jb;
            jb.desc = "DualArch yu=" + std::to_string(yu).substr(0,3) + " yl=" + std::to_string(yl).substr(0,4);
            build_dual_arch_around_track(yu, yl, jb.b, jb.edges);
            jb.allow_cable = true;
            jobs.push_back(std::move(jb));
        }
    }

    // Sweep Family 4: Sub-Deck Truss Arch
    for (double ym : {-3.5, -2.8, -2.0, -1.5}) {
        Job jb;
        jb.desc = "SubDeck ym=" + std::to_string(ym).substr(0,4);
        build_subdeck_truss_arch(ym, jb.b, jb.edges);
        jb.allow_cable = false;
        jobs.push_back(std::move(jb));
    }

    std::cout << "Launching " << jobs.size() << " topology optimizations across 10 threads...\n";

    std::atomic<size_t> next_idx{0};
    std::mutex mtx;
    int global_best_score = -1;
    double global_best_cost = 9999.0;
    Bridge global_best_bridge;
    std::string global_best_desc;

    auto worker = [&]() {
        while (true) {
            size_t idx = next_idx.fetch_add(1);
            if (idx >= jobs.size()) break;
            auto& jb = jobs[idx];
            auto res = optimize_beams(jb.b, jb.edges, jb.allow_cable);
            if (res.first > 0) {
                Bridge fb = jb.b;
                finalize_bridge(fb, res.second);
                std::lock_guard<std::mutex> lk(mtx);
                if (res.first > global_best_score || (res.first == global_best_score && fb.cost < global_best_cost)) {
                    global_best_score = res.first;
                    global_best_cost = fb.cost;
                    global_best_bridge = fb;
                    global_best_desc = jb.desc;
                    std::cout << "[NEW BEST] " << global_best_score << " t (cost " << std::fixed << std::setprecision(2)
                              << global_best_cost << ", beams " << (fb.beams.size() - 12) << ", joints "
                              << (fb.joints.size() - 19) << ") <- " << jb.desc << "\n";
                    save_json(fb, "best_cand.json");
                }
            }
        }
    };

    std::vector<std::thread> pool;
    for (int t = 0; t < 10; t++) pool.emplace_back(worker);
    for (auto& th : pool) th.join();

    std::cout << "\nDONE SWEEP! Best: " << global_best_score << " t (" << global_best_cost << " coins) [" << global_best_desc << "]\n";
    return 0;
}
