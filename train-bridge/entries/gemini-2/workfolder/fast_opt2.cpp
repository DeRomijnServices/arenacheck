#include <iostream>
#include <fstream>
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
#include <map>

enum MatType { TRACK = 0, WOOD = 1, STEEL = 2, CABLE = 3 };

struct Joint {
    std::string name;
    int xi, yi;
    double x, y;
    bool fixed;
};

struct EdgeSpec {
    int j1, j2;
    int level;      // 1..15 capacity level
    bool is_cable;  // true if cable ladder (1c, 2c, 3c, 4c)
};

struct Beam {
    int j1, j2;
    MatType mat;
    int edge_id; // -1 for track, else index in vector<EdgeSpec>
    double L, price_per_m, weight_per_m, pull_limit, push_limit, EA;
};

struct Bridge {
    std::vector<Joint> joints;
    std::vector<Beam> beams;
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
    int xi = std::max(-120, std::min(600, (int)std::llround(x * 10.0)));
    int yi = std::max(-120, std::min(160, (int)std::llround(y * 10.0)));
    if (yi < 0) xi = std::max(0, std::min(480, xi));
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

Beam make_beam(const Bridge& b, int j1, int j2, MatType mat, int eid) {
    double L = std::hypot(b.joints[j2].x - b.joints[j1].x, b.joints[j2].y - b.joints[j1].y);
    Beam bm{j1, j2, mat, eid, L, 0, 0, 0, 0, 0};
    if (mat == TRACK) { bm.weight_per_m = 0.25; bm.pull_limit = 150.0; bm.push_limit = 150.0; bm.EA = 80000.0; }
    else if (mat == WOOD) { bm.price_per_m = 1.0; bm.weight_per_m = 0.05; bm.pull_limit = 40.0; bm.push_limit = std::min(40.0, 1000.0 / (L * L)); bm.EA = 10000.0; }
    else if (mat == STEEL) { bm.price_per_m = 5.0; bm.weight_per_m = 0.10; bm.pull_limit = 200.0; bm.push_limit = std::min(200.0, 6000.0 / (L * L)); bm.EA = 80000.0; }
    else { bm.price_per_m = 1.5; bm.weight_per_m = 0.02; bm.pull_limit = 100.0; bm.push_limit = 0.0; bm.EA = 20000.0; }
    return bm;
}

// Expand EdgeSpec into homogeneous beams!
// If allow_fine_wood: level 1..4 = 1..4 wood, 5 = 1 steel, 6..9 = (L<=4.8 ? 6..9 wood : 2 steel), 10 = 2 steel, 15 = 3 steel
// If steel_ladder (for arch segments or when beam slots get full): level 1..4 = 1..4 wood, 5 = 1 steel, 6 = 2 steel, 7 = 3 steel, 8 = 4 steel
void expand_edge(const EdgeSpec& es, double L, bool fine_wood, std::vector<MatType>& out) {
    out.clear();
    if (es.level <= 0) return;
    if (es.is_cable) {
        for (int i = 0; i < es.level; i++) out.push_back(CABLE);
        return;
    }
    if (fine_wood && L <= 4.95) {
        if (es.level <= 4) { for (int i = 0; i < es.level; i++) out.push_back(WOOD); }
        else if (es.level == 5) { out.push_back(STEEL); }
        else if (es.level <= 9) { for (int i = 0; i < es.level; i++) out.push_back(WOOD); }
        else if (es.level == 10) { out.push_back(STEEL); out.push_back(STEEL); }
        else if (es.level <= 14) { for (int i = 0; i < es.level; i++) out.push_back(WOOD); }
        else { out.push_back(STEEL); out.push_back(STEEL); out.push_back(STEEL); }
    } else {
        if (es.level <= 4) { for (int i = 0; i < es.level; i++) out.push_back(WOOD); }
        else {
            int ns = (es.level == 5) ? 1 : (es.level <= 10 ? 2 : (es.level <= 15 ? 3 : 4));
            for (int i = 0; i < ns; i++) out.push_back(STEEL);
        }
    }
}

int next_level(int lvl, double L, bool is_cable, bool fine_wood) {
    if (is_cable) return lvl + 1;
    if (fine_wood && L <= 4.95) return lvl + 1;
    if (lvl < 5) return lvl + 1;
    if (lvl == 5) return 10;
    if (lvl == 10) return 15;
    return 20;
}

bool build_from_specs(Bridge& b, const std::vector<EdgeSpec>& specs, bool fine_wood, bool check_foldup = true) {
    if (b.joints.size() - 19 > 40) return false;
    for (size_t i = 19; i < b.joints.size(); i++) {
        int xi = b.joints[i].xi, yi = b.joints[i].yi;
        if (xi < -120 || xi > 600 || yi < -120 || yi > 160) return false;
        if (yi < 0 && (xi < 0 || xi > 480)) return false;
        for (size_t j = 0; j < i; j++) if (b.joints[j].xi == xi && b.joints[j].yi == yi) return false;
    }
    b.beams.clear();
    for (int i = 0; i < 12; i++) b.beams.push_back(make_beam(b, i, i + 1, TRACK, -1));
    b.cost = 0.0;
    std::vector<int> use(b.joints.size(), 0);
    std::vector<MatType> mats;
    for (size_t s = 0; s < specs.size(); s++) {
        if (specs[s].level <= 0) continue;
        int j1 = specs[s].j1, j2 = specs[s].j2;
        if (j1 == j2) return false;
        double x1 = b.joints[j1].x, y1 = b.joints[j1].y;
        double x2 = b.joints[j2].x, y2 = b.joints[j2].y;
        double L = std::hypot(x2 - x1, y2 - y1);
        if (L < 0.5 - 1e-9 || L > 30.0 + 1e-9) return false;
        if (cuts_quadrant(x1, y1, x2, y2, false) || cuts_quadrant(x1, y1, x2, y2, true)) return false;
        // Never mix wood/cable parallel to track piece! Track piece is EA=80000 steel stiffness!
        if ((j1 < 12 && j2 == j1 + 1) || (j2 < 12 && j1 == j2 + 1)) {
            mats.clear();
            int ns = (specs[s].level <= 5) ? 1 : 2;
            for (int q = 0; q < ns; q++) mats.push_back(STEEL);
        } else {
            expand_edge(specs[s], L, fine_wood, mats);
        }
        for (MatType m : mats) {
            Beam bm = make_beam(b, j1, j2, m, (int)s);
            b.cost += bm.price_per_m * bm.L;
            b.beams.push_back(bm);
            use[j1]++; use[j2]++;
        }
    }
    if (b.beams.size() - 12 > 150) return false;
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
            int piv = col; double best = std::abs(K[col * ndof + col]);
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
    std::vector<double> M(A, A + n * n), b(rhs, rhs + n);
    for (int col = 0; col < n; col++) {
        int piv = col; double best = std::abs(M[col * n + col]);
        for (int r = col + 1; r < n; r++) { double v = std::abs(M[r * n + col]); if (v > best) { best = v; piv = r; } }
        if (best < 1e-30) return false;
        if (piv != col) { for (int c = col; c < n; c++) std::swap(M[col * n + c], M[piv * n + c]); std::swap(b[col], b[piv]); }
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

struct EvalRes {
    int score = 0;
    int fail_beam = -1; // index in b.beams
    std::vector<double> edge_peak_ratio;
    std::vector<double> edge_min_force;
};

EvalRes evaluate(const Bridge& b, int num_specs, bool exact) {
    EvalRes er;
    er.edge_peak_ratio.assign(num_specs, 0.0);
    er.edge_min_force.assign(num_specs, 1e9);

    int nj = (int)b.joints.size(), nb = (int)b.beams.size();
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
    std::vector<double> cur_epeak(num_specs, 0.0), cur_emin(num_specs, 1e9);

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
                std::fill(u.begin(), u.end(), 1e9); return false;
            }
            if (cables.empty()) break;
            bool changed = false; int worst_c = -1; double worst_v = 0.0;
            for (int c : cables) {
                if (broken[c]) continue;
                double u1x = pb[c].d1x >= 0 ? u[pb[c].d1x] : 0.0, u1y = pb[c].d1y >= 0 ? u[pb[c].d1y] : 0.0;
                double u2x = pb[c].d2x >= 0 ? u[pb[c].d2x] : 0.0, u2y = pb[c].d2y >= 0 ? u[pb[c].d2y] : 0.0;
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

    int W = 20, last_safe_W = 19;
    while (W <= 2000) {
        int extra = W - 20;
        double c1 = 2.0 + (extra + 0) / 4, c2 = 2.0 + (extra + 1) / 4, c3 = 2.0 + (extra + 2) / 4, c4 = 2.0 + (extra + 3) / 4;
        double axles[10] = {6.0, 6.0, c1 * 0.5, c1 * 0.5, c2 * 0.5, c2 * 0.5, c3 * 0.5, c3 * 0.5, c4 * 0.5, c4 * 0.5};

        std::fill(cur_epeak.begin(), cur_epeak.end(), 0.0);
        std::fill(cur_emin.begin(), cur_emin.end(), 1e9);
        double max_r = 0.0, max_d = 0.0;
        bool collapsed = false, broke_any = false;

        for (int step = 0; step < 22 && !collapsed; step++) {
            double axle_loads[13] = {0};
            for (int a = 0; a < 10; a++) { int pos = step - a; if (pos >= 0 && pos <= 12) axle_loads[pos] += axles[a]; }
            while (true) {
                solve_state(axle_loads);
                double md = 0.0;
                for (int i = 0; i < ndof; i++) md = std::max(md, std::abs(u[i]));
                max_d = std::max(max_d, md);
                if (md > 1.00001) {
                    if (er.fail_beam < 0) {
                        double best_se = -1.0;
                        for (int e = 12; e < nb; e++) {
                            if (broken[e] || (b.beams[e].mat == CABLE && !tight[e])) continue;
                            double u1x = pb[e].d1x >= 0 ? u[pb[e].d1x] : 0.0, u1y = pb[e].d1y >= 0 ? u[pb[e].d1y] : 0.0;
                            double u2x = pb[e].d2x >= 0 ? u[pb[e].d2x] : 0.0, u2y = pb[e].d2y >= 0 ? u[pb[e].d2y] : 0.0;
                            double dL = pb[e].c * (u2x - u1x) + pb[e].s * (u2y - u1y);
                            double se = pb[e].k * dL * dL;
                            if (se > best_se) { best_se = se; er.fail_beam = e; }
                        }
                    }
                    collapsed = true; break;
                }
                int worst_e = -1; double worst_ratio = 1.00001;
                for (int e = 0; e < nb; e++) {
                    if (broken[e] || (b.beams[e].mat == CABLE && !tight[e])) continue;
                    double u1x = pb[e].d1x >= 0 ? u[pb[e].d1x] : 0.0, u1y = pb[e].d1y >= 0 ? u[pb[e].d1y] : 0.0;
                    double u2x = pb[e].d2x >= 0 ? u[pb[e].d2x] : 0.0, u2y = pb[e].d2y >= 0 ? u[pb[e].d2y] : 0.0;
                    double force = pb[e].k * (pb[e].c * (u2x - u1x) + pb[e].s * (u2y - u1y));
                    double ratio = (force >= 0.0) ? (force / b.beams[e].pull_limit) : ((-force) / b.beams[e].push_limit);
                    int eid = b.beams[e].edge_id;
                    if (eid >= 0) {
                        cur_epeak[eid] = std::max(cur_epeak[eid], ratio);
                        cur_emin[eid] = std::min(cur_emin[eid], force);
                    }
                    max_r = std::max(max_r, ratio);
                    if (ratio > worst_ratio) { worst_ratio = ratio; worst_e = e; }
                }
                if (worst_e < 0) break;
                if (!exact && broken_cnt == 0 && W > last_safe_W + 1) {
                    W = last_safe_W + 1; exact = true; goto restart_W;
                }
                broke_any = true; broken[worst_e] = 1; broken_cnt++;
                if (er.fail_beam < 0) er.fail_beam = worst_e;
                if (b.beams[worst_e].mat == TRACK) { collapsed = true; break; }
            }
        }
        if (collapsed) {
            if (!exact && broken_cnt == 0 && W > last_safe_W + 1) {
                er.fail_beam = -1; W = last_safe_W + 1; exact = true; goto restart_W;
            }
            break;
        }
        last_safe_W = W;
        er.edge_peak_ratio = cur_epeak;
        er.edge_min_force = cur_emin;
        if (exact || broken_cnt > 0 || broke_any) W += 1;
        else {
            double m = std::max(max_r, max_d);
            int stepW = (m < 0.45) ? 48 : (m < 0.70 ? 24 : (m < 0.85 ? 12 : (m < 0.94 ? 4 : 1)));
            if (W < 2000 && W + stepW > 2000) stepW = 2000 - W;
            W += stepW;
        }
        continue;
        restart_W:;
    }
    er.score = (last_safe_W < 20) ? 0 : last_safe_W;
    return er;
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

// Ultra-fast homogeneous ladder greedy sizing (~15ms per complete bridge!)
int size_bridge(Bridge& base_j, std::vector<EdgeSpec>& specs, bool fine_wood, bool try_cable_convert) {
    // Ensure 12 track-parallel slots exist in specs[0..11] with level=0 initially!
    Bridge b = base_j;
    if (!build_from_specs(b, specs, fine_wood)) return -1;
    int best_score = 0;
    auto best_specs = specs;

    for (int step = 0; step < 95; step++) {
        b = base_j;
        if (!build_from_specs(b, specs, fine_wood)) break;
        EvalRes er = evaluate(b, (int)specs.size(), false);

        // Optional: convert pure-tension wood edges (min_force > +2.0t) to cable if valid and improves/saves cost!
        if (try_cable_convert && step == 4 && er.score > 100) {
            for (size_t s = 12; s < specs.size(); s++) {
                if (!specs[s].is_cable && specs[s].level >= 1 && specs[s].level <= 3 && er.edge_min_force[s] > 1.5) {
                    auto ns = specs; ns[s].is_cable = true; ns[s].level = 1;
                    Bridge tb = base_j;
                    if (build_from_specs(tb, ns, fine_wood)) {
                        EvalRes ter = evaluate(tb, (int)ns.size(), false);
                        if (ter.score >= er.score) { specs = ns; er = ter; b = tb; }
                    }
                }
            }
        }

        if (er.score > best_score) { best_score = er.score; best_specs = specs; }
        if (er.score >= 2000 || er.fail_beam < 0) break;

        int fb = er.fail_beam;
        int eid = (fb < 12) ? fb : b.beams[fb].edge_id;
        if (eid < 0) break;

        double L = std::hypot(base_j.joints[specs[eid].j2].x - base_j.joints[specs[eid].j1].x,
                              base_j.joints[specs[eid].j2].y - base_j.joints[specs[eid].j1].y);
        auto ns = specs;
        if (eid < 12) ns[eid].level = (ns[eid].level == 0) ? 5 : 10;
        else ns[eid].level = next_level(ns[eid].level, L, ns[eid].is_cable, fine_wood);

        Bridge tb = base_j;
        if (build_from_specs(tb, ns, fine_wood)) {
            specs = ns;
        } else {
            // Budget or beam limit hit! Try downgrading lowest-ratio over-provisioned edge (e.g. steel with ratio < 0.19 -> 1x wood!)
            bool freed = false;
            int best_down = -1; double lowest_r = 0.45;
            for (size_t s = 12; s < specs.size(); s++) {
                if (specs[s].level > 1 && er.edge_peak_ratio[s] < lowest_r) {
                    // Check if downgrading doesn't over-stress
                    if (specs[s].level == 5 && er.edge_peak_ratio[s] < 0.18) { lowest_r = er.edge_peak_ratio[s]; best_down = (int)s; }
                    else if (specs[s].level != 5 && er.edge_peak_ratio[s] < 0.42) { lowest_r = er.edge_peak_ratio[s]; best_down = (int)s; }
                }
            }
            if (best_down >= 0) {
                auto ds = specs;
                if (ds[best_down].level == 5) ds[best_down].level = 1;
                else if (ds[best_down].level == 10 && !fine_wood) ds[best_down].level = 5;
                else ds[best_down].level -= 1;
                Bridge db = base_j;
                if (build_from_specs(db, ds, fine_wood)) {
                    EvalRes der = evaluate(db, (int)ds.size(), false);
                    if (der.score >= er.score - 8) {
                        specs = ds;
                        freed = true;
                    }
                }
            }
            if (!freed) break;
        }
    }
    specs = best_specs;
    return best_score;
}

// Parameterized crossing-arch / K-arch / wing-arch builder
void make_candidate(double y_top, double shape_p, int mode, double y_wing, double mid_frac,
                    Bridge& b, std::vector<EdgeSpec>& specs) {
    b = make_base_joints();
    specs.clear();
    // 0..11 reserved for optional parallel track reinforcement!
    for (int i = 0; i < 12; i++) specs.push_back({i, i + 1, 0, false});

    int L2 = 15, R2 = 16, L1 = 13, R1 = 14, T0 = 0, T12 = 12, LB = 17, RB = 18;
    std::vector<int> A(13);
    A[0] = L2; A[12] = R2;
    for (int k = 1; k <= 11; k++) {
        double x = 4.0 * k;
        double u = std::abs(x - 24.0) / 24.0;
        double ya = y_top - (y_top - (-8.0)) * std::pow(u, shape_p);
        if (std::abs(ya) < 0.7) ya = (ya < 0 ? -0.7 : 0.7);
        A[k] = add_user_joint(b, "A" + std::to_string(k), x, ya);
    }
    // Arch rib starts at level 5 (1x steel)
    for (int k = 0; k < 12; k++) specs.push_back({A[k], A[k + 1], 5, false});

    // Optional L1/R1 rock wall brace (mode bit 1)
    if (mode & 1) {
        specs.push_back({L1, A[1], 1, false});
        specs.push_back({R1, A[11], 1, false});
    }
    // Optional L1-T1 and R1-T11 direct rock knee struts (mode bit 2)
    if (mode & 2) {
        specs.push_back({L1, 1, 1, false});
        specs.push_back({R1, 11, 1, false});
    }

    // Optional mid-web K-joints for high arch (mid_frac > 0)
    std::vector<int> M(12, -1);
    for (int k = 1; k <= 11; k++) {
        double ya = b.joints[A[k]].y;
        if (mid_frac > 0.1 && ya > 5.3) {
            M[k] = add_user_joint(b, "M" + std::to_string(k), 4.0 * k, ya * mid_frac);
            specs.push_back({k, M[k], 1, false});
            specs.push_back({M[k], A[k], 1, false});
        } else {
            specs.push_back({k, A[k], 1, false});
        }
    }

    // Web diagonals
    specs.push_back({T0, A[1], 1, false});
    specs.push_back({T12, A[11], 1, false});
    for (int k = 1; k <= 10; k++) {
        if (M[k] >= 0 && M[k + 1] >= 0) {
            specs.push_back({M[k], k + 1, 1, false});
            specs.push_back({M[k], A[k + 1], 1, false});
            if (mode & 4) {
                specs.push_back({M[k + 1], k, 1, false});
                specs.push_back({M[k + 1], A[k], 1, false});
            }
        } else if (M[k + 1] >= 0) {
            specs.push_back({k, M[k + 1], 1, false});
            specs.push_back({A[k], M[k + 1], 1, false});
        } else if (M[k] >= 0) {
            specs.push_back({M[k], k + 1, 1, false});
            specs.push_back({M[k], A[k + 1], 1, false});
        } else {
            double d1 = std::hypot(b.joints[k + 1].x - b.joints[A[k]].x, b.joints[k + 1].y - b.joints[A[k]].y);
            double d2 = std::hypot(b.joints[A[k + 1]].x - b.joints[k].x, b.joints[A[k + 1]].y - b.joints[k].y);
            if (mode & 4) {
                // X-bracing in every panel!
                specs.push_back({A[k], k + 1, 1, false});
                specs.push_back({k, A[k + 1], 1, false});
            } else {
                if (d1 <= d2) specs.push_back({A[k], k + 1, 1, false});
                else specs.push_back({k, A[k + 1], 1, false});
            }
        }
    }

    // Optional Wing Pinch-Point Eliminator over T1..T3 and T9..T11!
    if (y_wing > 0.5) {
        int W2 = add_user_joint(b, "W2", 8.0, y_wing);
        int W3 = add_user_joint(b, "W3", 12.0, std::max(y_wing + 0.5, b.joints[A[3]].y + 2.5));
        int W10 = add_user_joint(b, "W10", 40.0, y_wing);
        int W9 = add_user_joint(b, "W9", 36.0, std::max(y_wing + 0.5, b.joints[A[9]].y + 2.5));
        specs.push_back({1, W2, 1, false}); specs.push_back({2, W2, 1, false});
        specs.push_back({W2, W3, 1, false}); specs.push_back({2, W3, 1, false});
        specs.push_back({3, W3, 1, false}); specs.push_back({W3, A[4], 1, false});
        specs.push_back({11, W10, 1, false}); specs.push_back({10, W10, 1, false});
        specs.push_back({W10, W9, 1, false}); specs.push_back({10, W9, 1, false});
        specs.push_back({9, W9, 1, false}); specs.push_back({W9, A[8], 1, false});
    }

    // Optional LB / RB backstay cables to A3 / A4 and A9 / A8! (mode bit 8)
    if (mode & 8) {
        if (b.joints[A[3]].y > 0.5 && std::hypot(b.joints[A[3]].x - (-12.0), b.joints[A[3]].y) <= 30.0) {
            specs.push_back({LB, A[3], 1, true});
            specs.push_back({RB, A[9], 1, true});
        }
        if (b.joints[A[4]].y > 0.5 && std::hypot(b.joints[A[4]].x - (-12.0), b.joints[A[4]].y) <= 30.0) {
            specs.push_back({LB, A[4], 1, true});
            specs.push_back({RB, A[8], 1, true});
        }
    }
}

int main() {
    auto t_start = std::chrono::steady_clock::now();

    struct Config {
        double yt, p, yw, mf;
        int mode;
        bool fine_wood, try_cab;
    };
    std::vector<Config> cfgs;
    for (double yt : {3.8, 4.5, 5.2, 6.0, 7.2, 8.5, 10.0, 11.5}) {
        for (double p : {1.6, 1.85, 2.0, 2.25}) {
            for (int mode : {0, 1, 3, 5, 9, 13}) {
                for (double yw : {0.0, 3.2}) {
                    double mf = (yt > 5.6) ? 0.5 : 0.0;
                    for (bool fw : {true, false}) {
                        cfgs.push_back({yt, p, yw, mf, mode, fw, true});
                    }
                }
            }
        }
    }

    std::cout << "Phase 1: Testing " << cfgs.size() << " arch configurations across 10 cores...\n";

    std::atomic<size_t> next_i{0};
    std::mutex mtx;

    struct TopEntry {
        int score;
        double cost;
        Bridge base_j;
        std::vector<EdgeSpec> specs;
        bool fine_wood;
        Config cfg;
    };
    std::vector<TopEntry> top_list;
    int best_global = 0;

    auto worker1 = [&]() {
        while (true) {
            auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration<double>(now - t_start).count() > 22.0) break;
            size_t i = next_i.fetch_add(1);
            if (i >= cfgs.size()) break;
            const auto& c = cfgs[i];
            Bridge bj;
            std::vector<EdgeSpec> sp;
            make_candidate(c.yt, c.p, c.mode, c.yw, c.mf, bj, sp);
            int sc = size_bridge(bj, sp, c.fine_wood, c.try_cab);
            if (sc > 400) {
                Bridge fb = bj;
                if (!build_from_specs(fb, sp, c.fine_wood)) continue;
                EvalRes exact_er = evaluate(fb, (int)sp.size(), true);
                sc = exact_er.score;
                std::lock_guard<std::mutex> lk(mtx);
                top_list.push_back({sc, fb.cost, bj, sp, c.fine_wood, c});
                if (sc > best_global) {
                    best_global = sc;
                    std::cout << "[P1 BEST] " << sc << " t (cost " << std::fixed << std::setprecision(2) << fb.cost
                              << ", beams " << (fb.beams.size() - 12) << ", joints " << (fb.joints.size() - 19)
                              << ") yt=" << c.yt << " p=" << c.p << " mode=" << c.mode << " yw=" << c.yw
                              << " fw=" << c.fine_wood << "\n";
                    save_json(fb, "best_opt.json");
                }
            }
        }
    };

    {
        std::vector<std::thread> pool;
        for (int t = 0; t < 10; t++) pool.emplace_back(worker1);
        for (auto& th : pool) th.join();
    }

    if (top_list.empty()) return 0;
    std::sort(top_list.begin(), top_list.end(), [](const TopEntry& a, const TopEntry& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.cost < b.cost;
    });

    std::cout << "Phase 2: Coordinate + Beam Hill-Climbing on top seeds across 10 cores...\n";

    auto worker2 = [&](int tid) {
        std::mt19937 rng(1337 + tid * 997);
        TopEntry cur = top_list[tid % std::min<size_t>(5, top_list.size())];

        while (true) {
            auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration<double>(now - t_start).count() > 38.0) break;

            Bridge cand_j = cur.base_j;
            int nuj = (int)cand_j.joints.size() - 19;
            if (nuj <= 0) break;

            // Perturb 1 or 2 symmetric pairs of joints by +-0.1..0.8m!
            int np = (rng() % 2) + 1;
            for (int q = 0; q < np; q++) {
                int jid = 19 + (rng() % nuj);
                int dxi = ((int)(rng() % 11) - 5); // -0.5 to +0.5m
                int dyi = ((int)(rng() % 15) - 7); // -0.7 to +0.7m
                if (dxi == 0 && dyi == 0) dyi = 2;

                int old_xi = cand_j.joints[jid].xi;
                int old_yi = cand_j.joints[jid].yi;
                int nxi = std::max(0, std::min(480, old_xi + dxi));
                int nyi = std::max(-120, std::min(160, old_yi + dyi));
                cand_j.joints[jid].xi = nxi; cand_j.joints[jid].x = nxi / 10.0;
                cand_j.joints[jid].yi = nyi; cand_j.joints[jid].y = nyi / 10.0;

                // Find mirror joint near (480 - old_xi, old_yi)
                for (size_t m = 19; m < cand_j.joints.size(); m++) {
                    if ((int)m != jid && std::abs(cand_j.joints[m].xi - (480 - old_xi)) <= 2 &&
                        std::abs(cand_j.joints[m].yi - old_yi) <= 2) {
                        int mxi = 480 - nxi;
                        cand_j.joints[m].xi = mxi; cand_j.joints[m].x = mxi / 10.0;
                        cand_j.joints[m].yi = nyi; cand_j.joints[m].y = nyi / 10.0;
                        break;
                    }
                }
            }

            // Re-run beam sizing from base skeleton!
            std::vector<EdgeSpec> sp = cur.specs;
            for (size_t s = 0; s < 12; s++) sp[s].level = 0;
            for (size_t s = 12; s < 24 && s < sp.size(); s++) sp[s].level = 5; // arch rib starts 1x steel
            for (size_t s = 24; s < sp.size(); s++) sp[s].level = 1;

            int fast_sc = size_bridge(cand_j, sp, cur.fine_wood, true);
            if (fast_sc >= cur.score) {
                Bridge fb = cand_j;
                if (!build_from_specs(fb, sp, cur.fine_wood)) continue;
                EvalRes exact_er = evaluate(fb, (int)sp.size(), true);
                int sc = exact_er.score;
                if (sc > cur.score || (sc == cur.score && fb.cost < cur.cost - 0.05)) {
                    cur.score = sc; cur.cost = fb.cost; cur.base_j = cand_j; cur.specs = sp;
                    std::lock_guard<std::mutex> lk(mtx);
                    if (sc > best_global) {
                        best_global = sc;
                        std::cout << "[P2 BEST] " << sc << " t (cost " << std::fixed << std::setprecision(2) << fb.cost
                                  << ", beams " << (fb.beams.size() - 12) << ", joints " << (fb.joints.size() - 19) << ")\n";
                        save_json(fb, "best_opt.json");
                    }
                }
            }
        }
    };

    {
        std::vector<std::thread> pool;
        for (int t = 0; t < 10; t++) pool.emplace_back(worker2, t);
        for (auto& th : pool) th.join();
    }

    std::cout << "FINISHED! Final Best Score: " << best_global << " t\n";
    return 0;
}
