#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <map>
#include <set>
#include <algorithm>
#include <iomanip>
#include <cctype>

struct Joint {
    std::string name;
    double x, y;
    bool fixed;
};

enum MatType { TRACK = 0, WOOD = 1, STEEL = 2, CABLE = 3 };

struct Beam {
    int j1, j2;
    MatType mat;
    int user_idx; // -1 for track, 0..M-1 for user
    double L;
    double price_per_m;
    double weight_per_m;
    double pull_limit;
    double push_limit;
    double EA;
};

struct Bridge {
    std::vector<Joint> joints; // 0..12 are T0..T12, 13..18 are L1,R1,L2,R2,LB,RB, 19.. are user
    std::map<std::string, int> name_to_id;
    std::vector<Beam> beams; // 0..11 are track, 12.. are user
};

// Minimal JSON parser tailored for {"joints": {"a": [x, y], ...}, "beams": [["A", "B", "mat"], ...]}
struct JsonVal {
    enum Type { OBJ, ARR, STR, NUM } type;
    std::map<std::string, JsonVal> obj;
    std::vector<JsonVal> arr;
    std::string str;
    double num = 0;
};

class JsonParser {
    std::string s;
    size_t p = 0;
    void skip_ws() {
        while (p < s.size() && std::isspace((unsigned char)s[p])) p++;
    }
public:
    JsonParser(const std::string& str) : s(str) {}
    JsonVal parse() {
        skip_ws();
        if (p >= s.size()) throw std::runtime_error("Unexpected EOF");
        char c = s[p];
        if (c == '{') {
            JsonVal v; v.type = JsonVal::OBJ;
            p++; skip_ws();
            if (p < s.size() && s[p] == '}') { p++; return v; }
            while (true) {
                JsonVal k = parse();
                if (k.type != JsonVal::STR) throw std::runtime_error("Expected string key");
                skip_ws();
                if (p >= s.size() || s[p] != ':') throw std::runtime_error("Expected ':'");
                p++;
                v.obj[k.str] = parse();
                skip_ws();
                if (p < s.size() && s[p] == ',') { p++; continue; }
                if (p < s.size() && s[p] == '}') { p++; break; }
                throw std::runtime_error("Expected ',' or '}'");
            }
            return v;
        } else if (c == '[') {
            JsonVal v; v.type = JsonVal::ARR;
            p++; skip_ws();
            if (p < s.size() && s[p] == ']') { p++; return v; }
            while (true) {
                v.arr.push_back(parse());
                skip_ws();
                if (p < s.size() && s[p] == ',') { p++; continue; }
                if (p < s.size() && s[p] == ']') { p++; break; }
                throw std::runtime_error("Expected ',' or ']'");
            }
            return v;
        } else if (c == '"') {
            JsonVal v; v.type = JsonVal::STR;
            p++;
            while (p < s.size() && s[p] != '"') {
                if (s[p] == '\\') { p++; if (p < s.size()) v.str += s[p++]; }
                else v.str += s[p++];
            }
            if (p >= s.size()) throw std::runtime_error("Unterminated string");
            p++;
            return v;
        } else {
            JsonVal v; v.type = JsonVal::NUM;
            size_t start = p;
            if (s[p] == '-' || s[p] == '+') p++;
            while (p < s.size() && (std::isdigit((unsigned char)s[p]) || s[p] == '.' || s[p] == 'e' || s[p] == 'E' || s[p] == '-' || s[p] == '+')) p++;
            v.num = std::stod(s.substr(start, p - start));
            return v;
        }
    }
};

bool cuts_quadrant(double x1, double y1, double x2, double y2, bool right_wall) {
    // Check if exist t in (0, 1) such that (right_wall ? x(t) > 48 : x(t) < 0) and y(t) < 0
    double ax = right_wall ? (x1 - 48.0) : (-x1);
    double bx = right_wall ? (x2 - 48.0) : (-x2);
    // Need x_val(t) = ax + t*(bx - ax) > 0 AND y_val(t) = -y1 + t*(-y2 - (-y1)) > 0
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

bool load_and_validate(const std::string& filename, Bridge& b, std::string& err, double& total_cost) {
    std::ifstream ifs(filename);
    if (!ifs) { err = "Cannot open file"; return false; }
    std::stringstream ss; ss << ifs.rdbuf();
    JsonVal root;
    try {
        JsonParser jp(ss.str());
        root = jp.parse();
    } catch (const std::exception& e) {
        err = std::string("JSON parse error: ") + e.what();
        return false;
    }

    b.joints.clear();
    b.name_to_id.clear();
    b.beams.clear();

    auto add_fixed_or_track = [&](const std::string& name, double x, double y, bool fixed) {
        int id = (int)b.joints.size();
        b.joints.push_back({name, x, y, fixed});
        b.name_to_id[name] = id;
    };

    for (int i = 0; i <= 12; i++) {
        add_fixed_or_track("T" + std::to_string(i), i * 4.0, 0.0, (i == 0 || i == 12));
    }
    add_fixed_or_track("L1", 0.0, -4.0, true);
    add_fixed_or_track("R1", 48.0, -4.0, true);
    add_fixed_or_track("L2", 0.0, -8.0, true);
    add_fixed_or_track("R2", 48.0, -8.0, true);
    add_fixed_or_track("LB", -12.0, 0.0, true);
    add_fixed_or_track("RB", 60.0, 0.0, true);

    std::set<std::pair<int,int>> occupied;
    for (const auto& j : b.joints) {
        occupied.insert({(int)std::llround(j.x * 10.0), (int)std::llround(j.y * 10.0)});
    }

    if (root.type != JsonVal::OBJ || !root.obj.count("joints") || !root.obj.count("beams")) {
        err = "Missing joints or beams"; return false;
    }

    const auto& jmap = root.obj.at("joints").obj;
    if (jmap.size() > 40) { err = "Too many user joints (>40)"; return false; }

    for (const auto& kv : jmap) {
        const std::string& name = kv.first;
        if (name.empty() || name.size() > 8) { err = "Invalid joint name length: " + name; return false; }
        for (char c : name) if (!std::isalnum((unsigned char)c)) { err = "Invalid char in joint name: " + name; return false; }
        if (b.name_to_id.count(name)) { err = "Taken joint name: " + name; return false; }
        if (kv.second.type != JsonVal::ARR || kv.second.arr.size() != 2) { err = "Bad coords for " + name; return false; }
        int xi = (int)std::llround(kv.second.arr[0].num * 10.0);
        int yi = (int)std::llround(kv.second.arr[1].num * 10.0);
        double x = xi / 10.0;
        double y = yi / 10.0;
        if (x < -12.0 - 1e-9 || x > 60.0 + 1e-9 || y < -12.0 - 1e-9 || y > 16.0 + 1e-9) {
            err = "Joint out of bounds: " + name; return false;
        }
        if (yi < 0 && (xi < 0 || xi > 480)) {
            err = "Joint inside rock: " + name; return false;
        }
        if (occupied.count({xi, yi})) {
            err = "Duplicate joint coordinates at " + name; return false;
        }
        occupied.insert({xi, yi});
        add_fixed_or_track(name, x, y, false);
    }

    // Add 12 track pieces first
    for (int i = 0; i < 12; i++) {
        b.beams.push_back({i, i + 1, TRACK, -1, 4.0, 0.0, 0.25, 150.0, 150.0, 80000.0});
    }

    const auto& barr = root.obj.at("beams").arr;
    if (barr.size() > 150) { err = "Too many user beams (>150)"; return false; }

    std::vector<int> joint_use(b.joints.size(), 0);
    total_cost = 0.0;
    for (size_t idx = 0; idx < barr.size(); idx++) {
        const auto& item = barr[idx];
        if (item.type != JsonVal::ARR || item.arr.size() != 3) { err = "Invalid beam entry"; return false; }
        std::string n1 = item.arr[0].str;
        std::string n2 = item.arr[1].str;
        std::string mat_s = item.arr[2].str;
        if (!b.name_to_id.count(n1) || !b.name_to_id.count(n2)) {
            err = "Unknown joint in beam: " + n1 + " - " + n2; return false;
        }
        int id1 = b.name_to_id[n1], id2 = b.name_to_id[n2];
        if (id1 == id2) { err = "Zero length beam on " + n1; return false; }
        joint_use[id1]++; joint_use[id2]++;
        double x1 = b.joints[id1].x, y1 = b.joints[id1].y;
        double x2 = b.joints[id2].x, y2 = b.joints[id2].y;
        double L = std::hypot(x2 - x1, y2 - y1);
        if (L < 0.5 - 1e-9 || L > 30.0 + 1e-9) {
            err = "Beam length out of [0.5, 30]: " + std::to_string(L) + " (" + n1 + "-" + n2 + ")";
            return false;
        }
        if (cuts_quadrant(x1, y1, x2, y2, false) || cuts_quadrant(x1, y1, x2, y2, true)) {
            err = "Beam cuts through rock: " + n1 + "-" + n2;
            return false;
        }
        Beam bm;
        bm.j1 = id1; bm.j2 = id2; bm.user_idx = (int)idx; bm.L = L;
        if (mat_s == "wood") {
            bm.mat = WOOD; bm.price_per_m = 1.0; bm.weight_per_m = 0.05;
            bm.pull_limit = 40.0; bm.push_limit = std::min(40.0, 1000.0 / (L * L)); bm.EA = 10000.0;
        } else if (mat_s == "steel") {
            bm.mat = STEEL; bm.price_per_m = 5.0; bm.weight_per_m = 0.10;
            bm.pull_limit = 200.0; bm.push_limit = std::min(200.0, 6000.0 / (L * L)); bm.EA = 80000.0;
        } else if (mat_s == "cable") {
            bm.mat = CABLE; bm.price_per_m = 1.5; bm.weight_per_m = 0.02;
            bm.pull_limit = 100.0; bm.push_limit = 0.0; bm.EA = 20000.0;
        } else {
            err = "Unknown material: " + mat_s; return false;
        }
        total_cost += bm.price_per_m * L;
        b.beams.push_back(bm);
    }

    if (total_cost > 800.000001) {
        err = "Over budget: " + std::to_string(total_cost);
        return false;
    }

    for (size_t id = 19; id < b.joints.size(); id++) {
        if (joint_use[id] == 0) {
            err = "Unused user joint: " + b.joints[id].name;
            return false;
        }
    }

    // Fold-up check
    std::vector<int> dof_map(b.joints.size(), -1);
    int ndof = 0;
    for (size_t i = 0; i < b.joints.size(); i++) {
        if (!b.joints[i].fixed) {
            dof_map[i] = ndof;
            ndof += 2;
        }
    }
    std::vector<double> K(ndof * ndof, 0.0);
    for (const auto& bm : b.beams) {
        double dx = b.joints[bm.j2].x - b.joints[bm.j1].x;
        double dy = b.joints[bm.j2].y - b.joints[bm.j1].y;
        double c = dx / bm.L, s = dy / bm.L;
        double k = bm.EA / bm.L;
        double g[4] = {-c, -s, c, s};
        int d1 = dof_map[bm.j1], d2 = dof_map[bm.j2];
        int dofs[4] = { d1 >= 0 ? d1 : -1, d1 >= 0 ? d1 + 1 : -1,
                        d2 >= 0 ? d2 : -1, d2 >= 0 ? d2 + 1 : -1 };
        for (int a = 0; a < 4; a++) {
            if (dofs[a] < 0) continue;
            for (int bb = 0; bb < 4; bb++) {
                if (dofs[bb] < 0) continue;
                K[dofs[a] * ndof + dofs[bb]] += k * g[a] * g[bb];
            }
        }
    }
    double max_diag = 0.0;
    for (int i = 0; i < ndof; i++) max_diag = std::max(max_diag, K[i * ndof + i]);
    if (max_diag <= 0.0) { err = "Bridge folds up (zero stiffness)"; return false; }
    for (double& v : K) v /= max_diag;

    for (int col = 0; col < ndof; col++) {
        int piv = col;
        double best = std::abs(K[col * ndof + col]);
        for (int r = col + 1; r < ndof; r++) {
            double val = std::abs(K[r * ndof + col]);
            if (val > best) { best = val; piv = r; }
        }
        if (best < 1e-10) {
            err = "Bridge folds up (pivot = " + std::to_string(best) + ")";
            return false;
        }
        if (piv != col) {
            for (int c = col; c < ndof; c++) std::swap(K[col * ndof + c], K[piv * ndof + c]);
        }
        double diag = K[col * ndof + col];
        for (int r = col + 1; r < ndof; r++) {
            double f = K[r * ndof + col] / diag;
            if (f == 0.0) continue;
            for (int c = col + 1; c < ndof; c++) K[r * ndof + c] -= f * K[col * ndof + c];
        }
    }

    return true;
}

// Dense Cholesky with fallback to partial-pivoting LU if near-singular
bool solve_linear(int n, std::vector<double>& A, const std::vector<double>& rhs, std::vector<double>& x) {
    // Try Cholesky: A is overwritten with L
    std::vector<double> L = A;
    bool chol_ok = true;
    for (int i = 0; i < n; i++) {
        for (int j = 0; j <= i; j++) {
            double sum = L[i * n + j];
            for (int k = 0; k < j; k++) sum -= L[i * n + k] * L[j * n + k];
            if (i == j) {
                if (sum <= 1e-18) { chol_ok = false; break; }
                L[i * n + i] = std::sqrt(sum);
            } else {
                L[i * n + j] = sum / L[j * n + j];
            }
        }
        if (!chol_ok) break;
    }
    x.assign(n, 0.0);
    if (chol_ok) {
        for (int i = 0; i < n; i++) {
            double sum = rhs[i];
            for (int k = 0; k < i; k++) sum -= L[i * n + k] * x[k];
            x[i] = sum / L[i * n + i];
        }
        for (int i = n - 1; i >= 0; i--) {
            double sum = x[i];
            for (int k = i + 1; k < n; k++) sum -= L[k * n + i] * x[k];
            x[i] = sum / L[i * n + i];
        }
        return true;
    }
    // Fallback Gaussian elimination with partial pivoting
    std::vector<double> M = A;
    std::vector<double> b = rhs;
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

struct BreakEvent {
    int train_weight;
    int step;
    int user_idx; // -1 for track
    int track_idx;
    double ratio;
};

struct SimResult {
    int score = 0;
    std::string collapse_reason;
    int collapse_weight = 0;
    int collapse_step = 0;
    std::vector<BreakEvent> breaks;
    double max_ratio_at_20 = 0.0;
    double max_disp_at_20 = 0.0;
};

SimResult simulate(const Bridge& b) {
    SimResult res;
    int nj = (int)b.joints.size();
    int nb = (int)b.beams.size();
    std::vector<int> dof_map(nj, -1);
    int ndof = 0;
    for (int i = 0; i < nj; i++) {
        if (!b.joints[i].fixed) {
            dof_map[i] = ndof;
            ndof += 2;
        }
    }

    struct PreBeam {
        int d1x, d1y, d2x, d2y;
        double c, s, k, w_half;
    };
    std::vector<PreBeam> pb(nb);
    std::vector<int> cable_indices;
    for (int e = 0; e < nb; e++) {
        const auto& bm = b.beams[e];
        int d1 = dof_map[bm.j1], d2 = dof_map[bm.j2];
        pb[e].d1x = d1; pb[e].d1y = d1 >= 0 ? d1 + 1 : -1;
        pb[e].d2x = d2; pb[e].d2y = d2 >= 0 ? d2 + 1 : -1;
        pb[e].c = (b.joints[bm.j2].x - b.joints[bm.j1].x) / bm.L;
        pb[e].s = (b.joints[bm.j2].y - b.joints[bm.j1].y) / bm.L;
        pb[e].k = bm.EA / bm.L;
        pb[e].w_half = 0.5 * bm.weight_per_m * bm.L;
        if (bm.mat == CABLE) cable_indices.push_back(e);
    }

    std::vector<bool> broken(nb, false);
    std::vector<bool> tight(nb, true);

    std::vector<double> K(ndof * ndof);
    std::vector<double> rhs(ndof);
    std::vector<double> u(ndof);

    auto solve_state = [&](const double axle_loads[13]) -> bool {
        // Reset tight to true for unbroken cables
        for (int c : cable_indices) if (!broken[c]) tight[c] = true;

        std::fill(rhs.begin(), rhs.end(), 0.0);
        for (int e = 0; e < nb; e++) {
            if (broken[e]) continue;
            if (pb[e].d1y >= 0) rhs[pb[e].d1y] -= pb[e].w_half;
            if (pb[e].d2y >= 0) rhs[pb[e].d2y] -= pb[e].w_half;
        }
        for (int t = 1; t <= 11; t++) {
            if (axle_loads[t] != 0.0) {
                rhs[dof_map[t] + 1] -= axle_loads[t];
            }
        }

        for (int iter = 0; iter < 200; iter++) {
            std::fill(K.begin(), K.end(), 0.0);
            for (int e = 0; e < nb; e++) {
                double k = pb[e].k;
                if (broken[e] || (b.beams[e].mat == CABLE && !tight[e])) k *= 1e-8;
                double c = pb[e].c, s = pb[e].s;
                double g[4] = {-c, -s, c, s};
                int dofs[4] = {pb[e].d1x, pb[e].d1y, pb[e].d2x, pb[e].d2y};
                for (int a = 0; a < 4; a++) {
                    if (dofs[a] < 0) continue;
                    int row = dofs[a] * ndof;
                    double ga = k * g[a];
                    for (int bb = 0; bb < 4; bb++) {
                        if (dofs[bb] < 0) continue;
                        K[row + dofs[bb]] += ga * g[bb];
                    }
                }
            }
            if (!solve_linear(ndof, K, rhs, u)) {
                std::fill(u.begin(), u.end(), 1e9);
                return false;
            }
            bool changed = false;
            int worst_c = -1;
            double worst_viol = 0.0;
            for (int c : cable_indices) {
                if (broken[c]) continue;
                double u1x = pb[c].d1x >= 0 ? u[pb[c].d1x] : 0.0;
                double u1y = pb[c].d1y >= 0 ? u[pb[c].d1y] : 0.0;
                double u2x = pb[c].d2x >= 0 ? u[pb[c].d2x] : 0.0;
                double u2y = pb[c].d2y >= 0 ? u[pb[c].d2y] : 0.0;
                double dL = pb[c].c * (u2x - u1x) + pb[c].s * (u2y - u1y);
                double vf = pb[c].k * dL;
                if (tight[c] && vf < -1e-7) {
                    if (iter < 15) { tight[c] = false; changed = true; }
                    else if (-vf > worst_viol) { worst_viol = -vf; worst_c = c; }
                } else if (!tight[c] && vf > 1e-7) {
                    if (iter < 15) { tight[c] = true; changed = true; }
                    else if (vf > worst_viol) { worst_viol = vf; worst_c = c; }
                }
            }
            if (iter >= 15 && worst_c >= 0) {
                tight[worst_c] = !tight[worst_c];
                changed = true;
            }
            if (!changed) break;
        }
        return true;
    };

    for (int W = 20; W <= 2000; W++) {
        int extra = W - 20;
        double c1 = 2.0 + (extra + 0) / 4;
        double c2 = 2.0 + (extra + 1) / 4;
        double c3 = 2.0 + (extra + 2) / 4;
        double c4 = 2.0 + (extra + 3) / 4;
        double axles[10] = {6.0, 6.0, c1 * 0.5, c1 * 0.5, c2 * 0.5, c2 * 0.5, c3 * 0.5, c3 * 0.5, c4 * 0.5, c4 * 0.5};

        for (int step = 0; step < 22; step++) {
            double axle_loads[13] = {0};
            for (int a = 0; a < 10; a++) {
                int pos = step - a;
                if (pos >= 0 && pos <= 12) axle_loads[pos] += axles[a];
            }

            while (true) {
                solve_state(axle_loads);

                double max_disp = 0.0;
                for (int i = 0; i < ndof; i++) max_disp = std::max(max_disp, std::abs(u[i]));
                if (W == 20) res.max_disp_at_20 = std::max(res.max_disp_at_20, max_disp);

                if (max_disp > 1.00001) {
                    res.collapse_reason = "Movement > 1m (" + std::to_string(max_disp) + "m)";
                    res.collapse_weight = W;
                    res.collapse_step = step;
                    return res;
                }

                int worst_e = -1;
                double worst_ratio = 1.00001;
                for (int e = 0; e < nb; e++) {
                    if (broken[e]) continue;
                    if (b.beams[e].mat == CABLE && !tight[e]) continue;
                    double u1x = pb[e].d1x >= 0 ? u[pb[e].d1x] : 0.0;
                    double u1y = pb[e].d1y >= 0 ? u[pb[e].d1y] : 0.0;
                    double u2x = pb[e].d2x >= 0 ? u[pb[e].d2x] : 0.0;
                    double u2y = pb[e].d2y >= 0 ? u[pb[e].d2y] : 0.0;
                    double dL = pb[e].c * (u2x - u1x) + pb[e].s * (u2y - u1y);
                    double force = pb[e].k * dL;
                    double ratio = 0.0;
                    if (force >= 0.0) ratio = force / b.beams[e].pull_limit;
                    else ratio = (-force) / b.beams[e].push_limit;
                    if (W == 20) res.max_ratio_at_20 = std::max(res.max_ratio_at_20, ratio);
                    if (ratio > worst_ratio) {
                        worst_ratio = ratio;
                        worst_e = e;
                    }
                }

                if (worst_e < 0) break;

                broken[worst_e] = true;
                res.breaks.push_back({W, step, b.beams[worst_e].user_idx, worst_e < 12 ? worst_e : -1, worst_ratio});
                if (b.beams[worst_e].mat == TRACK) {
                    res.collapse_reason = "Track piece T" + std::to_string(worst_e) + "-T" + std::to_string(worst_e + 1) + " broke";
                    res.collapse_weight = W;
                    res.collapse_step = step;
                    return res;
                }
            }
        }
        res.score = W;
    }
    res.collapse_reason = "Survived 2000t!";
    return res;
}

int main(int argc, char** argv) {
    std::string fname = argc > 1 ? argv[1] : "bridge.json";
    Bridge b;
    std::string err;
    double cost = 0.0;
    if (!load_and_validate(fname, b, err, cost)) {
        std::cout << "INVALID: " << err << "\n";
        return 1;
    }
    std::cout << std::fixed << std::setprecision(4);
    std::cout << "VALID! Cost: " << cost << " (" << std::setprecision(1) << cost << " coins), Joints: "
              << (b.joints.size() - 19) << "/40, Beams: " << (b.beams.size() - 12) << "/150\n";
    SimResult r = simulate(b);
    std::cout << "SCORE: " << r.score << " t\n";
    std::cout << std::setprecision(4) << "At 20t: max_ratio=" << r.max_ratio_at_20 << ", max_disp=" << r.max_disp_at_20 << "\n";
    if (r.score < 2000) {
        std::cout << "Collapsed at " << r.collapse_weight << " t (step " << r.collapse_step << "): " << r.collapse_reason << "\n";
    }
    if (!r.breaks.empty()) {
        std::cout << "Broken beams (" << r.breaks.size() << "):\n";
        for (const auto& ev : r.breaks) {
            if (ev.user_idx >= 0)
                std::cout << "  W=" << ev.train_weight << " step=" << ev.step << " beam #" << ev.user_idx << " (ratio=" << ev.ratio << ")\n";
            else
                std::cout << "  W=" << ev.train_weight << " step=" << ev.step << " TRACK #" << ev.track_idx << " (ratio=" << ev.ratio << ")\n";
        }
    }
    return 0;
}
