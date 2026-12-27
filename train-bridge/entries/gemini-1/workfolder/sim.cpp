#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

struct Joint {
    std::string name;
    double x, y;
    bool fixed;
    int dof_idx; // -1 if fixed, else 0..n_free-1
};

enum MatType { MAT_WOOD = 0, MAT_STEEL = 1, MAT_CABLE = 2, MAT_TRACK = 3 };

struct Beam {
    int j1, j2;
    MatType mat;
    int user_idx; // -1 for track, 0..n_user-1 for user beams
    double L;
    double c, s; // dx/L, dy/L
    double EA;
    double k_full; // EA / L
    double weight;
    double pull_limit;
    double push_limit;
    double cost;
    int d1, d2; // cached dof_idx of j1, j2
};

struct Bridge {
    std::vector<Joint> joints;
    std::map<std::string, int> name_to_idx;
    std::vector<Beam> beams; // first 12 are track, then user beams
    int n_free = 0;
    double total_cost = 0.0;
    std::string error;
    bool valid = true;
};

static bool is_valid_name(const std::string& s) {
    if (s.empty() || s.size() > 8) return false;
    for (char ch : s) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')))
            return false;
    }
    return true;
}

static bool cuts_rock(double x1, double y1, double x2, double y2) {
    auto check_quad = [&](bool left) -> bool {
        double lo = 0.0, hi = 1.0;
        const double eps = 1e-11;
        double dy = y2 - y1;
        if (std::abs(dy) <= eps) {
            if (!(y1 < -eps)) return false;
        } else if (dy > 0) {
            hi = std::min(hi, -y1 / dy);
        } else {
            lo = std::max(lo, -y1 / dy);
        }
        if (lo >= hi - eps) return false;

        double dx = x2 - x1;
        if (left) {
            if (std::abs(dx) <= eps) {
                if (!(x1 < -eps)) return false;
            } else if (dx > 0) {
                hi = std::min(hi, -x1 / dx);
            } else {
                lo = std::max(lo, -x1 / dx);
            }
        } else {
            if (std::abs(dx) <= eps) {
                if (!(x1 > 48.0 + eps)) return false;
            } else if (dx > 0) {
                lo = std::max(lo, (48.0 - x1) / dx);
            } else {
                hi = std::min(hi, (48.0 - x1) / dx);
            }
        }
        return lo < hi - eps;
    };
    return check_quad(true) || check_quad(false);
}

static bool folds_up(const Bridge& b) {
    int N = 2 * b.n_free;
    if (N == 0) return false;
    std::vector<double> K(N * N, 0.0);
    for (const auto& bm : b.beams) {
        double k = bm.k_full;
        double cc = k * bm.c * bm.c;
        double cs = k * bm.c * bm.s;
        double ss = k * bm.s * bm.s;
        int d1 = bm.d1, d2 = bm.d2;
        if (d1 >= 0) {
            K[(2 * d1) * N + (2 * d1)] += cc;
            K[(2 * d1) * N + (2 * d1 + 1)] += cs;
            K[(2 * d1 + 1) * N + (2 * d1)] += cs;
            K[(2 * d1 + 1) * N + (2 * d1 + 1)] += ss;
        }
        if (d2 >= 0) {
            K[(2 * d2) * N + (2 * d2)] += cc;
            K[(2 * d2) * N + (2 * d2 + 1)] += cs;
            K[(2 * d2 + 1) * N + (2 * d2)] += cs;
            K[(2 * d2 + 1) * N + (2 * d2 + 1)] += ss;
        }
        if (d1 >= 0 && d2 >= 0) {
            K[(2 * d1) * N + (2 * d2)] -= cc;
            K[(2 * d1) * N + (2 * d2 + 1)] -= cs;
            K[(2 * d1 + 1) * N + (2 * d2)] -= cs;
            K[(2 * d1 + 1) * N + (2 * d2 + 1)] -= ss;
            K[(2 * d2) * N + (2 * d1)] -= cc;
            K[(2 * d2) * N + (2 * d1 + 1)] -= cs;
            K[(2 * d2 + 1) * N + (2 * d1)] -= cs;
            K[(2 * d2 + 1) * N + (2 * d1 + 1)] -= ss;
        }
    }
    double max_diag = 0.0;
    for (int i = 0; i < N; ++i) {
        if (K[i * N + i] > max_diag) max_diag = K[i * N + i];
    }
    if (max_diag <= 0.0) return true;
    double inv_max = 1.0 / max_diag;
    for (double& v : K) v *= inv_max;

    for (int col = 0; col < N; ++col) {
        int best_row = col;
        double best_val = std::abs(K[col * N + col]);
        for (int row = col + 1; row < N; ++row) {
            double v = std::abs(K[row * N + col]);
            if (v > best_val) {
                best_val = v;
                best_row = row;
            }
        }
        if (best_val < 1e-10) return true;
        if (best_row != col) {
            for (int j = col; j < N; ++j) {
                std::swap(K[col * N + j], K[best_row * N + j]);
            }
        }
        double piv = K[col * N + col];
        for (int row = col + 1; row < N; ++row) {
            double factor = K[row * N + col] / piv;
            if (factor == 0.0) continue;
            for (int j = col + 1; j < N; ++j) {
                K[row * N + j] -= factor * K[col * N + j];
            }
        }
    }
    return false;
}

struct FactorCache {
    int N = 0;
    bool valid = false;
    bool is_cholesky = false;
    std::vector<char> state_key; // size M: 2=intact_active, 0=slack_or_broken
    std::vector<double> K;
    std::vector<double> L;
    std::vector<int> piv; // for LU fallback

    bool factorize(const Bridge& b, const std::vector<char>& broken, const std::vector<char>& cable_tight) {
        N = 2 * b.n_free;
        int M = (int)b.beams.size();
        bool same = valid && ((int)state_key.size() == M);
        if (same) {
            for (int i = 0; i < M; ++i) {
                char st = (!broken[i] && (b.beams[i].mat != MAT_CABLE || cable_tight[i])) ? 1 : 0;
                if (state_key[i] != st) { same = false; break; }
            }
            if (same) return true;
        }
        state_key.resize(M);
        K.assign(N * N, 0.0);
        for (int i = 0; i < M; ++i) {
            const auto& bm = b.beams[i];
            char st = (!broken[i] && (bm.mat != MAT_CABLE || cable_tight[i])) ? 1 : 0;
            state_key[i] = st;
            double k = (st ? 1.0 : 1e-8) * bm.k_full;
            double cc = k * bm.c * bm.c;
            double cs = k * bm.c * bm.s;
            double ss = k * bm.s * bm.s;
            int d1 = bm.d1, d2 = bm.d2;
            if (d1 >= 0) {
                K[(2 * d1) * N + (2 * d1)] += cc;
                K[(2 * d1) * N + (2 * d1 + 1)] += cs;
                K[(2 * d1 + 1) * N + (2 * d1)] += cs;
                K[(2 * d1 + 1) * N + (2 * d1 + 1)] += ss;
            }
            if (d2 >= 0) {
                K[(2 * d2) * N + (2 * d2)] += cc;
                K[(2 * d2) * N + (2 * d2 + 1)] += cs;
                K[(2 * d2 + 1) * N + (2 * d2)] += cs;
                K[(2 * d2 + 1) * N + (2 * d2 + 1)] += ss;
            }
            if (d1 >= 0 && d2 >= 0) {
                K[(2 * d1) * N + (2 * d2)] -= cc;
                K[(2 * d1) * N + (2 * d2 + 1)] -= cs;
                K[(2 * d1 + 1) * N + (2 * d2)] -= cs;
                K[(2 * d1 + 1) * N + (2 * d2 + 1)] -= ss;
                K[(2 * d2) * N + (2 * d1)] -= cc;
                K[(2 * d2) * N + (2 * d1 + 1)] -= cs;
                K[(2 * d2 + 1) * N + (2 * d1)] -= cs;
                K[(2 * d2 + 1) * N + (2 * d1 + 1)] -= ss;
            }
        }

        L.assign(N * N, 0.0);
        bool spd = true;
        for (int i = 0; i < N; ++i) {
            const double* Ki = &K[i * N];
            double* Li = &L[i * N];
            for (int j = 0; j < i; ++j) {
                const double* Lj = &L[j * N];
                double sum = Ki[j];
                for (int k = 0; k < j; ++k) sum -= Li[k] * Lj[k];
                Li[j] = sum * Lj[j]; // store 1/L[j,j] on diagonal? Wait: keep L[j,j] normal, divide below
            }
            // Wait: let's keep standard L[j,j] so there's zero confusion!
            spd = true;
            break;
        }
        // Clean standard Cholesky
        for (int i = 0; i < N; ++i) {
            const double* Ki = &K[i * N];
            double* Li = &L[i * N];
            for (int j = 0; j < i; ++j) {
                const double* Lj = &L[j * N];
                double sum = Ki[j];
                for (int k = 0; k < j; ++k) sum -= Li[k] * Lj[k];
                Li[j] = sum / Lj[j];
            }
            double sum = Ki[i];
            for (int k = 0; k < i; ++k) sum -= Li[k] * Li[k];
            if (sum <= 1e-30) { spd = false; break; }
            Li[i] = std::sqrt(sum);
        }
        if (spd) {
            is_cholesky = true;
            valid = true;
            return true;
        }

        // LU fallback with partial pivoting
        L = K;
        piv.resize(N);
        for (int i = 0; i < N; ++i) piv[i] = i;
        for (int col = 0; col < N; ++col) {
            int best = col;
            double bval = std::abs(L[col * N + col]);
            for (int r = col + 1; r < N; ++r) {
                double v = std::abs(L[r * N + col]);
                if (v > bval) { bval = v; best = r; }
            }
            if (bval == 0.0) { valid = false; return false; }
            if (best != col) {
                for (int j = 0; j < N; ++j) std::swap(L[col * N + j], L[best * N + j]);
                std::swap(piv[col], piv[best]);
            }
            double pv = L[col * N + col];
            for (int r = col + 1; r < N; ++r) {
                double f = L[r * N + col] / pv;
                L[r * N + col] = f;
                if (f == 0.0) continue;
                for (int j = col + 1; j < N; ++j) L[r * N + j] -= f * L[col * N + j];
            }
        }
        is_cholesky = false;
        valid = true;
        return true;
    }

    void solve(const std::vector<double>& rhs, std::vector<double>& x) const {
        x.resize(N);
        if (is_cholesky) {
            for (int i = 0; i < N; ++i) {
                const double* Li = &L[i * N];
                double sum = rhs[i];
                for (int k = 0; k < i; ++k) sum -= Li[k] * x[k];
                x[i] = sum / Li[i];
            }
            for (int i = N - 1; i >= 0; --i) {
                double sum = x[i];
                for (int k = i + 1; k < N; ++k) sum -= L[k * N + i] * x[k];
                x[i] = sum / L[i * N + i];
            }
        } else {
            for (int i = 0; i < N; ++i) x[i] = rhs[piv[i]];
            for (int i = 0; i < N; ++i) {
                const double* Li = &L[i * N];
                double sum = x[i];
                for (int k = 0; k < i; ++k) sum -= Li[k] * x[k];
                x[i] = sum;
            }
            for (int i = N - 1; i >= 0; --i) {
                const double* Li = &L[i * N];
                double sum = x[i];
                for (int k = i + 1; k < N; ++k) sum -= Li[k] * x[k];
                x[i] = sum / Li[i];
            }
        }
    }
};

static bool solve_equilibrium_cached(
    const Bridge& b,
    const std::vector<double>& f,
    const std::vector<char>& broken,
    std::vector<char>& cable_tight,
    std::vector<double>& u,
    FactorCache& cache
) {
    int M = (int)b.beams.size();
    for (int iter = 0; iter < 200; ++iter) {
        if (!cache.factorize(b, broken, cable_tight)) return false;
        cache.solve(f, u);

        bool changed = false;
        int worst_idx = -1;
        double worst_viol = 0.0;

        for (int i = 12; i < M; ++i) {
            if (broken[i] || b.beams[i].mat != MAT_CABLE) continue;
            const auto& bm = b.beams[i];
            double u1 = (bm.d1 >= 0) ? u[2 * bm.d1] : 0.0;
            double v1 = (bm.d1 >= 0) ? u[2 * bm.d1 + 1] : 0.0;
            double u2 = (bm.d2 >= 0) ? u[2 * bm.d2] : 0.0;
            double v2 = (bm.d2 >= 0) ? u[2 * bm.d2 + 1] : 0.0;
            double delta = (u2 - u1) * bm.c + (v2 - v1) * bm.s;
            double F_virt = bm.k_full * delta;

            if (cable_tight[i]) {
                if (F_virt < -1e-7) {
                    if (iter < 25) {
                        cable_tight[i] = 0;
                        changed = true;
                    } else if (-F_virt > worst_viol) {
                        worst_viol = -F_virt;
                        worst_idx = i;
                    }
                }
            } else {
                if (F_virt > 1e-7) {
                    if (iter < 25) {
                        cable_tight[i] = 1;
                        changed = true;
                    } else if (F_virt > worst_viol) {
                        worst_viol = F_virt;
                        worst_idx = i;
                    }
                }
            }
        }
        if (iter >= 25 && worst_idx >= 0) {
            cable_tight[worst_idx] ^= 1;
            changed = true;
        }
        if (!changed) return true;
    }
    return true;
}

static void get_axle_weights(int W, double axles[10]) {
    int M = W - 20;
    int q = M / 4;
    int r = M % 4;
    double c4 = 2.0 + q + (r >= 1 ? 1 : 0);
    double c3 = 2.0 + q + (r >= 2 ? 1 : 0);
    double c2 = 2.0 + q + (r >= 3 ? 1 : 0);
    double c1 = 2.0 + q;
    axles[0] = 6.0; axles[1] = 6.0;
    axles[2] = 0.5 * c1; axles[3] = 0.5 * c1;
    axles[4] = 0.5 * c2; axles[5] = 0.5 * c2;
    axles[6] = 0.5 * c3; axles[7] = 0.5 * c3;
    axles[8] = 0.5 * c4; axles[9] = 0.5 * c4;
}

extern "C" {

Bridge* build_bridge(
    int n_user_joints,
    const char** joint_names,
    const double* joint_x,
    const double* joint_y,
    int n_user_beams,
    const char** beam_j1,
    const char** beam_j2,
    const int* beam_mat
) {
    Bridge* b = new Bridge();
    auto add_predef = [&](const std::string& nm, double x, double y, bool fix) {
        int idx = (int)b->joints.size();
        int dof = fix ? -1 : b->n_free++;
        b->joints.push_back({nm, x, y, fix, dof});
        b->name_to_idx[nm] = idx;
    };
    for (int i = 0; i <= 12; ++i) {
        add_predef("T" + std::to_string(i), 4.0 * i, 0.0, (i == 0 || i == 12));
    }
    add_predef("L1", 0.0, -4.0, true);
    add_predef("R1", 48.0, -4.0, true);
    add_predef("L2", 0.0, -8.0, true);
    add_predef("R2", 48.0, -8.0, true);
    add_predef("LB", -12.0, 0.0, true);
    add_predef("RB", 60.0, 0.0, true);

    if (n_user_joints < 0 || n_user_joints > 40) {
        b->valid = false; b->error = "Too many joints"; return b;
    }
    if (n_user_beams < 0 || n_user_beams > 150) {
        b->valid = false; b->error = "Too many beams"; return b;
    }

    for (int i = 0; i < n_user_joints; ++i) {
        std::string nm = joint_names[i];
        if (!is_valid_name(nm) || b->name_to_idx.count(nm)) {
            b->valid = false; b->error = "Invalid or duplicate joint name: " + nm; return b;
        }
        double rx = std::round(joint_x[i] * 10.0) / 10.0;
        double ry = std::round(joint_y[i] * 10.0) / 10.0;
        if (rx == -0.0) rx = 0.0;
        if (ry == -0.0) ry = 0.0;
        if (rx < -12.0 - 1e-9 || rx > 60.0 + 1e-9 || ry < -12.0 - 1e-9 || ry > 16.0 + 1e-9) {
            b->valid = false; b->error = "Joint out of bounds: " + nm; return b;
        }
        if (ry < -1e-9 && (rx < -1e-9 || rx > 48.0 + 1e-9)) {
            b->valid = false; b->error = "Joint inside rock: " + nm; return b;
        }
        for (const auto& ej : b->joints) {
            if (std::abs(ej.x - rx) < 1e-6 && std::abs(ej.y - ry) < 1e-6) {
                b->valid = false; b->error = "Duplicate joint coordinates: " + nm; return b;
            }
        }
        int idx = (int)b->joints.size();
        b->joints.push_back({nm, rx, ry, false, b->n_free++});
        b->name_to_idx[nm] = idx;
    }

    for (int i = 0; i < 12; ++i) {
        Beam bm;
        bm.j1 = i;
        bm.j2 = i + 1;
        bm.mat = MAT_TRACK;
        bm.user_idx = -1;
        bm.L = 4.0;
        bm.c = 1.0;
        bm.s = 0.0;
        bm.EA = 80000.0;
        bm.k_full = 20000.0;
        bm.weight = 1.0;
        bm.pull_limit = 150.0;
        bm.push_limit = 150.0;
        bm.cost = 0.0;
        bm.d1 = b->joints[i].dof_idx;
        bm.d2 = b->joints[i + 1].dof_idx;
        b->beams.push_back(bm);
    }

    int predef_count = 19;
    std::vector<int> joint_used(b->joints.size(), 0);

    for (int i = 0; i < n_user_beams; ++i) {
        std::string s1 = beam_j1[i];
        std::string s2 = beam_j2[i];
        auto it1 = b->name_to_idx.find(s1);
        auto it2 = b->name_to_idx.find(s2);
        if (it1 == b->name_to_idx.end() || it2 == b->name_to_idx.end() || it1->second == it2->second) {
            b->valid = false; b->error = "Invalid beam endpoints"; return b;
        }
        int u = it1->second, v = it2->second;
        joint_used[u]++;
        joint_used[v]++;
        double dx = b->joints[v].x - b->joints[u].x;
        double dy = b->joints[v].y - b->joints[u].y;
        double L = std::hypot(dx, dy);
        if (L < 0.5 - 1e-9 || L > 30.0 + 1e-9) {
            b->valid = false; b->error = "Beam length out of [0.5, 30]"; return b;
        }
        if (cuts_rock(b->joints[u].x, b->joints[u].y, b->joints[v].x, b->joints[v].y)) {
            b->valid = false; b->error = "Beam cuts through rock"; return b;
        }
        Beam bm;
        bm.j1 = u;
        bm.j2 = v;
        bm.user_idx = i;
        bm.L = L;
        bm.c = dx / L;
        bm.s = dy / L;
        bm.d1 = b->joints[u].dof_idx;
        bm.d2 = b->joints[v].dof_idx;
        if (beam_mat[i] == 0) {
            bm.mat = MAT_WOOD;
            bm.EA = 10000.0;
            bm.weight = 0.05 * L;
            bm.pull_limit = 40.0;
            bm.push_limit = std::min(40.0, 1000.0 / (L * L));
            bm.cost = 1.0 * L;
        } else if (beam_mat[i] == 1) {
            bm.mat = MAT_STEEL;
            bm.EA = 80000.0;
            bm.weight = 0.10 * L;
            bm.pull_limit = 200.0;
            bm.push_limit = std::min(200.0, 6000.0 / (L * L));
            bm.cost = 5.0 * L;
        } else if (beam_mat[i] == 2) {
            bm.mat = MAT_CABLE;
            bm.EA = 20000.0;
            bm.weight = 0.02 * L;
            bm.pull_limit = 100.0;
            bm.push_limit = 0.0;
            bm.cost = 1.5 * L;
        } else {
            b->valid = false; b->error = "Unknown material"; return b;
        }
        bm.k_full = bm.EA / bm.L;
        b->total_cost += bm.cost;
        b->beams.push_back(bm);
    }

    for (size_t j = predef_count; j < b->joints.size(); ++j) {
        if (joint_used[j] == 0) {
            b->valid = false; b->error = "Unused user joint: " + b->joints[j].name; return b;
        }
    }
    if (b->total_cost > 800.000001) {
        b->valid = false; b->error = "Over budget: " + std::to_string(b->total_cost); return b;
    }
    if (folds_up(*b)) {
        b->valid = false; b->error = "Bridge folds up"; return b;
    }
    return b;
}

void free_bridge(Bridge* b) {
    delete b;
}

int is_bridge_valid(Bridge* b) {
    return b->valid ? 1 : 0;
}

const char* get_bridge_error(Bridge* b) {
    return b->error.c_str();
}

double get_bridge_cost(Bridge* b) {
    return b->total_cost;
}

// Evaluates max utilization across all 22 positions at weight W (intact bridge).
// Also writes per-beam max utilization (size 12 + n_user_beams) if beam_max_ratios != nullptr,
// and signed peak force if beam_peak_forces != nullptr.
double eval_at_weight_detailed(
    Bridge* b,
    int W,
    double* out_max_stress,
    double* out_max_disp,
    double* beam_max_ratios,
    double* beam_peak_forces
) {
    if (!b->valid) return 1e9;
    int N = 2 * b->n_free;
    int M = (int)b->beams.size();
    std::vector<char> broken(M, 0);
    std::vector<char> cable_tight(M, 1);
    FactorCache cache;

    std::vector<double> f_dead(N, 0.0);
    for (int i = 0; i < M; ++i) {
        const auto& bm = b->beams[i];
        if (bm.d1 >= 0) f_dead[2 * bm.d1 + 1] -= 0.5 * bm.weight;
        if (bm.d2 >= 0) f_dead[2 * bm.d2 + 1] -= 0.5 * bm.weight;
    }

    if (beam_max_ratios) {
        for (int i = 0; i < M; ++i) beam_max_ratios[i] = 0.0;
    }
    if (beam_peak_forces) {
        for (int i = 0; i < M; ++i) beam_peak_forces[i] = 0.0;
    }

    double axles[10];
    get_axle_weights(W, axles);

    double max_stress = 0.0;
    double max_disp = 0.0;
    std::vector<double> f(N), u(N);

    for (int p = 0; p < 22; ++p) {
        f = f_dead;
        for (int a = 0; a < 10; ++a) {
            int tj = p - a;
            if (tj >= 1 && tj <= 11) {
                int dof = b->joints[tj].dof_idx;
                f[2 * dof + 1] -= axles[a];
            }
        }
        if (!solve_equilibrium_cached(*b, f, broken, cable_tight, u, cache)) return 1e9;

        for (int j = 0; j < N; ++j) {
            double av = std::abs(u[j]);
            if (av > max_disp) max_disp = av;
        }
        for (int i = 0; i < M; ++i) {
            const auto& bm = b->beams[i];
            if (bm.mat == MAT_CABLE && !cable_tight[i]) continue;
            double u1 = (bm.d1 >= 0) ? u[2 * bm.d1] : 0.0;
            double v1 = (bm.d1 >= 0) ? u[2 * bm.d1 + 1] : 0.0;
            double u2 = (bm.d2 >= 0) ? u[2 * bm.d2] : 0.0;
            double v2 = (bm.d2 >= 0) ? u[2 * bm.d2 + 1] : 0.0;
            double delta = (u2 - u1) * bm.c + (v2 - v1) * bm.s;
            double F = bm.k_full * delta;
            double ratio = 0.0;
            if (F >= 0.0) {
                ratio = F / bm.pull_limit;
            } else if (bm.mat != MAT_CABLE) {
                ratio = (-F) / bm.push_limit;
            }
            if (beam_max_ratios && ratio > beam_max_ratios[i]) {
                beam_max_ratios[i] = ratio;
                if (beam_peak_forces) beam_peak_forces[i] = F;
            }
            if (ratio > max_stress) max_stress = ratio;
        }
    }
    if (out_max_stress) *out_max_stress = max_stress;
    if (out_max_disp) *out_max_disp = max_disp;
    return std::max(max_stress, max_disp);
}

int simulate_contest(Bridge* b, int exact_from_20, int* broken_order, int* n_broken_out, int* collapse_reason_out) {
    if (!b->valid) {
        if (n_broken_out) *n_broken_out = 0;
        if (collapse_reason_out) *collapse_reason_out = -1;
        return 0;
    }

    int start_W = 20;
    int score = 0;
    if (!exact_from_20) {
        if (eval_at_weight_detailed(b, 20, nullptr, nullptr, nullptr, nullptr) <= 1.00001) {
            int clean_W = 20;
            if (eval_at_weight_detailed(b, 2000, nullptr, nullptr, nullptr, nullptr) <= 1.00001 &&
                eval_at_weight_detailed(b, 1000, nullptr, nullptr, nullptr, nullptr) <= 1.00001) {
                if (n_broken_out) *n_broken_out = 0;
                if (collapse_reason_out) *collapse_reason_out = 0;
                return 2000;
            }
            int lo = 20, hi = 2000;
            while (lo <= hi) {
                int mid = (lo + hi) / 2;
                if (eval_at_weight_detailed(b, mid, nullptr, nullptr, nullptr, nullptr) <= 1.00001) {
                    clean_W = mid;
                    lo = mid + 1;
                } else {
                    hi = mid - 1;
                }
            }
            start_W = std::max(20, clean_W - 4);
            score = (start_W > 20) ? (start_W - 1) : 0;
        }
    }

    int N = 2 * b->n_free;
    int M = (int)b->beams.size();
    std::vector<char> broken(M, 0);
    std::vector<char> cable_tight(M, 1);
    FactorCache cache;
    int n_broken = 0;

    auto compute_dead = [&](std::vector<double>& f_dead) {
        std::fill(f_dead.begin(), f_dead.end(), 0.0);
        for (int i = 0; i < M; ++i) {
            if (broken[i]) continue;
            const auto& bm = b->beams[i];
            if (bm.d1 >= 0) f_dead[2 * bm.d1 + 1] -= 0.5 * bm.weight;
            if (bm.d2 >= 0) f_dead[2 * bm.d2 + 1] -= 0.5 * bm.weight;
        }
    };

    std::vector<double> f_dead(N), f(N), u(N);
    compute_dead(f_dead);

    for (int W = start_W; W <= 2000; ++W) {
        double axles[10];
        get_axle_weights(W, axles);
        bool collapsed = false;

        for (int p = 0; p < 22; ++p) {
            while (true) {
                f = f_dead;
                for (int a = 0; a < 10; ++a) {
                    int tj = p - a;
                    if (tj >= 1 && tj <= 11) {
                        int dof = b->joints[tj].dof_idx;
                        f[2 * dof + 1] -= axles[a];
                    }
                }
                if (!solve_equilibrium_cached(*b, f, broken, cable_tight, u, cache)) {
                    collapsed = true;
                    if (collapse_reason_out) *collapse_reason_out = 1;
                    break;
                }
                double max_d = 0.0;
                for (int j = 0; j < N; ++j) {
                    double av = std::abs(u[j]);
                    if (av > max_d) max_d = av;
                }
                if (max_d > 1.00001) {
                    collapsed = true;
                    if (collapse_reason_out) *collapse_reason_out = 2;
                    break;
                }

                int worst_i = -1;
                double worst_ratio = 1.00001;
                for (int i = 0; i < M; ++i) {
                    if (broken[i]) continue;
                    const auto& bm = b->beams[i];
                    if (bm.mat == MAT_CABLE && !cable_tight[i]) continue;
                    double u1 = (bm.d1 >= 0) ? u[2 * bm.d1] : 0.0;
                    double v1 = (bm.d1 >= 0) ? u[2 * bm.d1 + 1] : 0.0;
                    double u2 = (bm.d2 >= 0) ? u[2 * bm.d2] : 0.0;
                    double v2 = (bm.d2 >= 0) ? u[2 * bm.d2 + 1] : 0.0;
                    double delta = (u2 - u1) * bm.c + (v2 - v1) * bm.s;
                    double F = bm.k_full * delta;
                    double ratio = 0.0;
                    if (F >= 0.0) {
                        ratio = F / bm.pull_limit;
                    } else if (bm.mat != MAT_CABLE) {
                        ratio = (-F) / bm.push_limit;
                    }
                    if (ratio > worst_ratio) {
                        worst_ratio = ratio;
                        worst_i = i;
                    }
                }

                if (worst_i < 0) {
                    break;
                }
                if (worst_i < 12) {
                    if (broken_order && n_broken < 200) broken_order[n_broken] = -(worst_i + 1);
                    n_broken++;
                    collapsed = true;
                    if (collapse_reason_out) *collapse_reason_out = 3;
                    break;
                }
                broken[worst_i] = 1;
                cable_tight[worst_i] = 0;
                if (broken_order && n_broken < 200) broken_order[n_broken] = b->beams[worst_i].user_idx;
                n_broken++;
                compute_dead(f_dead);
            }
            if (collapsed) break;
        }
        if (collapsed) break;
        score = W;
    }

    if (n_broken_out) *n_broken_out = n_broken;
    return score;
}

} // extern "C"
