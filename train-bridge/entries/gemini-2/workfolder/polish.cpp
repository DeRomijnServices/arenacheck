#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cmath>
#include <map>
#include <algorithm>
#include <iomanip>
#include <random>
#include <thread>
#include <mutex>
#include <chrono>

// Reuse exact structures from sim.cpp to directly polish bridge.json!
enum MatType { TRACK = 0, WOOD = 1, STEEL = 2, CABLE = 3 };
struct Joint { std::string name; int xi, yi; double x, y; bool fixed; };
struct UBeam { int j1, j2; MatType mat; };
struct Beam { int j1, j2; MatType mat; int uidx; double L, pm, wm, pull, push, EA; };
struct State { std::vector<Joint> joints; std::vector<UBeam> ubeams; };

Beam mk_beam(const std::vector<Joint>& j, int j1, int j2, MatType m, int uidx) {
    double L = std::hypot(j[j2].x - j[j1].x, j[j2].y - j[j1].y);
    if (m == TRACK) return {j1, j2, m, uidx, L, 0.0, 0.25, 150.0, 150.0, 80000.0};
    if (m == WOOD) return {j1, j2, m, uidx, L, 1.0, 0.05, 40.0, std::min(40.0, 1000.0 / (L * L)), 10000.0};
    if (m == STEEL) return {j1, j2, m, uidx, L, 5.0, 0.10, 200.0, std::min(200.0, 6000.0 / (L * L)), 80000.0};
    return {j1, j2, m, uidx, L, 1.5, 0.02, 100.0, 0.0, 20000.0};
}

bool cuts_q(double x1, double y1, double x2, double y2, bool rw) {
    double ax = rw ? (x1 - 48.0) : (-x1), bx = rw ? (x2 - 48.0) : (-x2);
    auto pi = [](double a, double b, double& lo, double& hi) {
        if (a <= 1e-12 && b <= 1e-12) return false;
        if (a > 1e-12 && b > 1e-12) { lo = 0; hi = 1; return true; }
        double t = a / (a - b);
        if (a > 1e-12) { lo = 0; hi = t; } else { lo = t; hi = 1; }
        return hi > lo + 1e-12;
    };
    double lx, hx, ly, hy;
    if (!pi(ax, bx, lx, hx) || !pi(-y1, -y2, ly, hy)) return false;
    return std::min({1.0, hx, hy}) > std::max({0.0, lx, ly}) + 1e-11;
}

bool solve_lin(int n, const double* A, const double* rhs, double* x, double* L) {
    for (int i = 0; i < n * n; i++) L[i] = A[i];
    bool ok = true;
    for (int i = 0; i < n; i++) {
        int in = i * n;
        for (int j = 0; j < i; j++) {
            double s = L[in + j];
            for (int k = 0; k < j; k++) s -= L[in + k] * L[j * n + k];
            L[in + j] = s / L[j * n + j];
        }
        double s = L[in + i];
        for (int k = 0; k < i; k++) s -= L[in + k] * L[in + k];
        if (s <= 1e-18) { ok = false; break; }
        L[in + i] = std::sqrt(s);
    }
    if (!ok) return false;
    for (int i = 0; i < n; i++) {
        double s = rhs[i];
        for (int k = 0; k < i; k++) s -= L[i * n + k] * x[k];
        x[i] = s / L[i * n + i];
    }
    for (int i = n - 1; i >= 0; i--) {
        double s = x[i];
        for (int k = i + 1; k < n; k++) s -= L[k * n + i] * x[k];
        x[i] = s / L[i * n + i];
    }
    return true;
}

struct Res {
    bool valid = false;
    double cost = 0;
    int score = 0;
    int fail_e = -1; // 0..11 track, 12.. user
    double fail_f = 0;
    std::vector<double> pr;
};

Res eval_state(const State& st, bool exact) {
    Res r;
    if (st.joints.size() - 19 > 40 || st.ubeams.size() > 150) return r;
    for (size_t i = 19; i < st.joints.size(); i++) {
        int xi = st.joints[i].xi, yi = st.joints[i].yi;
        if (xi < -120 || xi > 600 || yi < -120 || yi > 160 || (yi < 0 && (xi < 0 || xi > 480))) return r;
        for (size_t j = 0; j < i; j++) if (st.joints[j].xi == xi && st.joints[j].yi == yi) return r;
    }
    std::vector<Beam> beams;
    for (int i = 0; i < 12; i++) beams.push_back(mk_beam(st.joints, i, i + 1, TRACK, -1));
    std::vector<int> use(st.joints.size(), 0);
    for (size_t i = 0; i < st.ubeams.size(); i++) {
        int j1 = st.ubeams[i].j1, j2 = st.ubeams[i].j2;
        if (j1 == j2) return r;
        double x1 = st.joints[j1].x, y1 = st.joints[j1].y, x2 = st.joints[j2].x, y2 = st.joints[j2].y;
        double L = std::hypot(x2 - x1, y2 - y1);
        if (L < 0.5 - 1e-9 || L > 30.0 + 1e-9) return r;
        if (cuts_q(x1, y1, x2, y2, false) || cuts_q(x1, y1, x2, y2, true)) return r;
        Beam bm = mk_beam(st.joints, j1, j2, st.ubeams[i].mat, (int)i);
        r.cost += bm.pm * bm.L;
        beams.push_back(bm);
        use[j1]++; use[j2]++;
    }
    if (r.cost > 800.000001) return r;
    for (size_t i = 19; i < st.joints.size(); i++) if (!use[i]) return r;

    int nj = (int)st.joints.size(), nb = (int)beams.size(), ndof = 0;
    std::vector<int> dm(nj, -1);
    for (int i = 0; i < nj; i++) if (!st.joints[i].fixed) { dm[i] = ndof; ndof += 2; }

    // Fold-up check
    {
        std::vector<double> K(ndof * ndof, 0.0);
        for (const auto& bm : beams) {
            double c = (st.joints[bm.j2].x - st.joints[bm.j1].x) / bm.L;
            double s = (st.joints[bm.j2].y - st.joints[bm.j1].y) / bm.L;
            double k = bm.EA / bm.L, g[4] = {-c, -s, c, s};
            int d[4] = {dm[bm.j1], dm[bm.j1] >= 0 ? dm[bm.j1] + 1 : -1, dm[bm.j2], dm[bm.j2] >= 0 ? dm[bm.j2] + 1 : -1};
            for (int a = 0; a < 4; a++) if (d[a] >= 0) for (int b = 0; b < 4; b++) if (d[b] >= 0) K[d[a] * ndof + d[b]] += k * g[a] * g[b];
        }
        double md = 0; for (int i = 0; i < ndof; i++) md = std::max(md, K[i * ndof + i]);
        if (md <= 0) return r;
        for (double& v : K) v /= md;
        for (int col = 0; col < ndof; col++) {
            int piv = col; double best = std::abs(K[col * ndof + col]);
            for (int rw = col + 1; rw < ndof; rw++) { double v = std::abs(K[rw * ndof + col]); if (v > best) { best = v; piv = rw; } }
            if (best < 1e-10) return r;
            if (piv != col) for (int c = col; c < ndof; c++) std::swap(K[col * ndof + c], K[piv * ndof + c]);
            double diag = K[col * ndof + col];
            for (int rw = col + 1; rw < ndof; rw++) {
                double f = K[rw * ndof + col] / diag;
                if (f != 0) for (int c = col + 1; c < ndof; c++) K[rw * ndof + c] -= f * K[col * ndof + c];
            }
        }
    }
    r.valid = true;
    r.pr.assign(nb, 0.0);

    struct PB { int d1x, d1y, d2x, d2y; double c, s, k, wh; };
    std::vector<PB> pb(nb);
    std::vector<int> cabs;
    for (int e = 0; e < nb; e++) {
        int d1 = dm[beams[e].j1], d2 = dm[beams[e].j2];
        pb[e] = {d1, d1 >= 0 ? d1 + 1 : -1, d2, d2 >= 0 ? d2 + 1 : -1,
                 (st.joints[beams[e].j2].x - st.joints[beams[e].j1].x) / beams[e].L,
                 (st.joints[beams[e].j2].y - st.joints[beams[e].j1].y) / beams[e].L,
                 beams[e].EA / beams[e].L, 0.5 * beams[e].wm * beams[e].L};
        if (beams[e].mat == CABLE) cabs.push_back(e);
    }
    std::vector<uint8_t> brk(nb, 0), tgt(nb, 1);
    int bcnt = 0;
    std::vector<double> K(ndof * ndof), Lb(ndof * ndof), rhs(ndof), u(ndof), cpr(nb, 0.0);

    int W = 20, safeW = 19;
    while (W <= 2000) {
        int ex = W - 20;
        double c1 = 2 + (ex + 0) / 4, c2 = 2 + (ex + 1) / 4, c3 = 2 + (ex + 2) / 4, c4 = 2 + (ex + 3) / 4;
        double ax[10] = {6, 6, c1 * .5, c1 * .5, c2 * .5, c2 * .5, c3 * .5, c3 * .5, c4 * .5, c4 * .5};
        std::fill(cpr.begin(), cpr.end(), 0.0);
        double mr = 0, md = 0;
        bool coll = false, ba = false;

        for (int step = 0; step < 22 && !coll; step++) {
            double al[13] = {0};
            for (int a = 0; a < 10; a++) { int p = step - a; if (p >= 0 && p <= 12) al[p] += ax[a]; }
            while (true) {
                for (int c : cabs) if (!brk[c]) tgt[c] = 1;
                std::fill(rhs.begin(), rhs.end(), 0.0);
                for (int e = 0; e < nb; e++) if (!brk[e]) {
                    if (pb[e].d1y >= 0) rhs[pb[e].d1y] -= pb[e].wh;
                    if (pb[e].d2y >= 0) rhs[pb[e].d2y] -= pb[e].wh;
                }
                for (int t = 1; t <= 11; t++) if (al[t] != 0) rhs[dm[t] + 1] -= al[t];
                for (int it = 0; it < 120; it++) {
                    std::fill(K.begin(), K.end(), 0.0);
                    for (int e = 0; e < nb; e++) {
                        double k = pb[e].k * ((brk[e] || (beams[e].mat == CABLE && !tgt[e])) ? 1e-8 : 1.0);
                        double g[4] = {-pb[e].c, -pb[e].s, pb[e].c, pb[e].s};
                        int d[4] = {pb[e].d1x, pb[e].d1y, pb[e].d2x, pb[e].d2y};
                        for (int a = 0; a < 4; a++) if (d[a] >= 0) {
                            int rw = d[a] * ndof; double ga = k * g[a];
                            for (int b = 0; b < 4; b++) if (d[b] >= 0) K[rw + d[b]] += ga * g[b];
                        }
                    }
                    if (!solve_lin(ndof, K.data(), rhs.data(), u.data(), Lb.data())) { std::fill(u.begin(), u.end(), 1e9); break; }
                    if (cabs.empty()) break;
                    bool ch = false; int wc = -1; double wv = 0;
                    for (int c : cabs) if (!brk[c]) {
                        double u1x = pb[c].d1x >= 0 ? u[pb[c].d1x] : 0, u1y = pb[c].d1y >= 0 ? u[pb[c].d1y] : 0;
                        double u2x = pb[c].d2x >= 0 ? u[pb[c].d2x] : 0, u2y = pb[c].d2y >= 0 ? u[pb[c].d2y] : 0;
                        double vf = pb[c].k * (pb[c].c * (u2x - u1x) + pb[c].s * (u2y - u1y));
                        if (tgt[c] && vf < -1e-7) { if (it < 15) { tgt[c] = 0; ch = true; } else if (-vf > wv) { wv = -vf; wc = c; } }
                        else if (!tgt[c] && vf > 1e-7) { if (it < 15) { tgt[c] = 1; ch = true; } else if (vf > wv) { wv = vf; wc = c; } }
                    }
                    if (it >= 15 && wc >= 0) { tgt[wc] = !tgt[wc]; ch = true; }
                    if (!ch) break;
                }
                double dmax = 0; for (int i = 0; i < ndof; i++) dmax = std::max(dmax, std::abs(u[i]));
                md = std::max(md, dmax);
                if (dmax > 1.00001) { coll = true; break; }
                int we = -1; double wr = 1.00001, wf = 0;
                for (int e = 0; e < nb; e++) if (!brk[e] && !(beams[e].mat == CABLE && !tgt[e])) {
                    double u1x = pb[e].d1x >= 0 ? u[pb[e].d1x] : 0, u1y = pb[e].d1y >= 0 ? u[pb[e].d1y] : 0;
                    double u2x = pb[e].d2x >= 0 ? u[pb[e].d2x] : 0, u2y = pb[e].d2y >= 0 ? u[pb[e].d2y] : 0;
                    double f = pb[e].k * (pb[e].c * (u2x - u1x) + pb[e].s * (u2y - u1y));
                    double rat = (f >= 0) ? (f / beams[e].pull) : ((-f) / beams[e].push);
                    cpr[e] = std::max(cpr[e], rat);
                    mr = std::max(mr, rat);
                    if (rat > wr) { wr = rat; we = e; wf = f; }
                }
                if (we < 0) break;
                if (!exact && bcnt == 0 && W > safeW + 1) { W = safeW + 1; exact = true; goto rw; }
                ba = true; brk[we] = 1; bcnt++;
                if (r.fail_e < 0) { r.fail_e = we; r.fail_f = wf; }
                if (beams[we].mat == TRACK) { coll = true; break; }
            }
        }
        if (coll) {
            if (!exact && bcnt == 0 && W > safeW + 1) { r.fail_e = -1; W = safeW + 1; exact = true; goto rw; }
            break;
        }
        safeW = W; r.pr = cpr;
        if (exact || bcnt > 0 || ba) W++;
        else {
            double m = std::max(mr, md);
            int sw = (m < .45) ? 48 : (m < .70 ? 24 : (m < .85 ? 12 : (m < .94 ? 4 : 1)));
            if (W < 2000 && W + sw > 2000) sw = 2000 - W;
            W += sw;
        }
        continue;
        rw:;
    }
    r.score = (safeW < 20) ? 0 : safeW;
    return r;
}

State load_bridge(const std::string& fname) {
    State st;
    auto add = [&](const std::string& nm, int xi, int yi, bool fx) { st.joints.push_back({nm, xi, yi, xi / 10.0, yi / 10.0, fx}); };
    for (int i = 0; i <= 12; i++) add("T" + std::to_string(i), i * 40, 0, (i == 0 || i == 12));
    add("L1", 0, -40, true); add("R1", 480, -40, true);
    add("L2", 0, -80, true); add("R2", 480, -80, true);
    add("LB", -120, 0, true); add("RB", 600, 0, true);
    std::map<std::string, int> mp;
    for (size_t i = 0; i < st.joints.size(); i++) mp[st.joints[i].name] = (int)i;

    std::ifstream ifs(fname);
    std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    // Parse joints
    size_t pj = s.find("\"joints\"");
    size_t pb = s.find("\"beams\"");
    size_t p = s.find('{', pj + 8) + 1;
    while (p < pb) {
        size_t q1 = s.find('"', p);
        if (q1 == std::string::npos || q1 > pb) break;
        size_t q2 = s.find('"', q1 + 1);
        std::string nm = s.substr(q1 + 1, q2 - q1 - 1);
        size_t lb = s.find('[', q2), cm = s.find(',', lb), rb = s.find(']', cm);
        double x = std::stod(s.substr(lb + 1, cm - lb - 1));
        double y = std::stod(s.substr(cm + 1, rb - cm - 1));
        int xi = (int)std::llround(x * 10), yi = (int)std::llround(y * 10);
        mp[nm] = (int)st.joints.size();
        add(nm, xi, yi, false);
        p = rb + 1;
    }
    p = s.find('[', pb) + 1;
    while (true) {
        size_t lb = s.find('[', p);
        if (lb == std::string::npos) break;
        size_t rb = s.find(']', lb);
        std::string sub = s.substr(lb + 1, rb - lb - 1);
        std::vector<std::string> toks;
        size_t sp = 0;
        while (true) {
            size_t a = sub.find('"', sp); if (a == std::string::npos) break;
            size_t b = sub.find('"', a + 1);
            toks.push_back(sub.substr(a + 1, b - a - 1));
            sp = b + 1;
        }
        MatType m = (toks[2] == "wood") ? WOOD : (toks[2] == "steel" ? STEEL : CABLE);
        st.ubeams.push_back({mp[toks[0]], mp[toks[1]], m});
        p = rb + 1;
    }
    return st;
}

void save_bridge(const State& st, const std::string& fname) {
    std::ofstream ofs(fname);
    ofs << std::fixed << std::setprecision(1) << "{\"joints\": {";
    for (size_t i = 19; i < st.joints.size(); i++) {
        if (i > 19) ofs << ", ";
        ofs << "\"" << st.joints[i].name << "\": [" << st.joints[i].x << ", " << st.joints[i].y << "]";
    }
    ofs << "}, \"beams\": [";
    for (size_t i = 0; i < st.ubeams.size(); i++) {
        if (i > 0) ofs << ", ";
        std::string ms = (st.ubeams[i].mat == WOOD) ? "wood" : (st.ubeams[i].mat == STEEL ? "steel" : "cable");
        ofs << "[\"" << st.joints[st.ubeams[i].j1].name << "\", \"" << st.joints[st.ubeams[i].j2].name << "\", \"" << ms << "\"]";
    }
    ofs << "]}\n";
}

int main() {
    auto t0 = std::chrono::steady_clock::now();
    State init = load_bridge("bridge.json");

    // Step 0: Check if replacing any 5x wood bundle on identical (j1,j2) with 1x steel frees beam slots at same cost!
    Res r0 = eval_state(init, true);
    std::cout << "Loaded bridge.json: score=" << r0.score << " cost=" << r0.cost << " beams=" << init.ubeams.size() << "\n";

    std::mutex mtx;
    State best_st = init;
    int best_sc = r0.score;
    double best_cost = r0.cost;

    auto worker = [&](int tid) {
        std::mt19937 rng(9001 + tid * 777);
        State cur = init;
        Res cr = r0;

        while (true) {
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > 20.0) break;
            State cand = cur;
            int op = rng() % 5;

            if (op == 0 && cr.fail_e >= 0) {
                // Directly reinforce the failing beam (including track piece T0-T1 or T11-T12 with cable/wood/steel!),
                // freeing budget by removing 1-2 lowest-utilized duplicate wood beams or compressing 5x wood -> 1x steel!
                if (cand.ubeams.size() >= 148) {
                    // Compress a >=5x wood bundle into 1x steel!
                    std::map<std::pair<int,int>, std::vector<int>> wbundles;
                    for (size_t u = 0; u < cand.ubeams.size(); u++) {
                        if (cand.ubeams[u].mat == WOOD) {
                            int a = std::min(cand.ubeams[u].j1, cand.ubeams[u].j2);
                            int b = std::max(cand.ubeams[u].j1, cand.ubeams[u].j2);
                            wbundles[{a, b}].push_back((int)u);
                        }
                    }
                    for (const auto& kv : wbundles) {
                        if (kv.second.size() >= 5) {
                            std::vector<int> rm(kv.second.begin(), kv.second.begin() + 5);
                            std::sort(rm.rbegin(), rm.rend());
                            for (int idx : rm) cand.ubeams.erase(cand.ubeams.begin() + idx);
                            cand.ubeams.push_back({kv.first.first, kv.first.second, STEEL});
                            break;
                        }
                    }
                }
                // Remove 1 or 2 lowest peak-ratio duplicate beams to free coins
                int nrem = (rng() % 2) + 1;
                for (int rmi = 0; rmi < nrem; rmi++) {
                    int best_u = -1; double low = 0.85;
                    for (size_t u = 0; u < cand.ubeams.size(); u++) {
                        int cnt = 0;
                        for (const auto& x : cand.ubeams)
                            if ((x.j1 == cand.ubeams[u].j1 && x.j2 == cand.ubeams[u].j2) ||
                                (x.j1 == cand.ubeams[u].j2 && x.j2 == cand.ubeams[u].j1)) cnt++;
                        if (cnt >= 2 && u + 12 < cr.pr.size() && cr.pr[u + 12] < low && cand.ubeams[u].mat == WOOD) {
                            low = cr.pr[u + 12]; best_u = (int)u;
                        }
                    }
                    if (best_u >= 0) cand.ubeams.erase(cand.ubeams.begin() + best_u);
                }
                // Add reinforcement on cr.fail_e (and optionally its mirror!)
                int j1 = (cr.fail_e < 12) ? cr.fail_e : cur.ubeams[cr.fail_e - 12].j1;
                int j2 = (cr.fail_e < 12) ? (cr.fail_e + 1) : cur.ubeams[cr.fail_e - 12].j2;
                MatType add_m = WOOD;
                if (cr.fail_e < 12) {
                    int pick = rng() % 3;
                    add_m = (pick == 0 && cr.fail_f > 0) ? CABLE : (pick == 1 ? WOOD : STEEL);
                } else {
                    add_m = cur.ubeams[cr.fail_e - 12].mat;
                }
                if (cand.ubeams.size() < 150) cand.ubeams.push_back({j1, j2, add_m});
            } else if (op <= 2) {
                // Fine joint coordinate tweak (+-0.1 or +-0.2m)
                int nuj = (int)cand.joints.size() - 19;
                int jid = 19 + (rng() % nuj);
                int dx = ((int)(rng() % 5) - 2);
                int dy = ((int)(rng() % 5) - 2);
                if (dx == 0 && dy == 0) dy = 1;
                int ox = cand.joints[jid].xi, oy = cand.joints[jid].yi;
                int nx = std::max(0, std::min(480, ox + dx)), ny = std::max(-120, std::min(160, oy + dy));
                cand.joints[jid].xi = nx; cand.joints[jid].x = nx / 10.0;
                cand.joints[jid].yi = ny; cand.joints[jid].y = ny / 10.0;
                if (rng() % 2 == 0) {
                    for (size_t m = 19; m < cand.joints.size(); m++) {
                        if ((int)m != jid && std::abs(cand.joints[m].xi - (480 - ox)) <= 4) {
                            cand.joints[m].xi = 480 - nx; cand.joints[m].x = (480 - nx) / 10.0;
                            cand.joints[m].yi = ny; cand.joints[m].y = ny / 10.0;
                            break;
                        }
                    }
                }
            } else {
                // Swap 1 duplicate wood beam from lowest-ratio edge to highest-ratio edge!
                int low_u = -1, high_u = -1;
                double lr = 0.85, hr = 0.85;
                for (size_t u = 0; u < cand.ubeams.size(); u++) {
                    if (u + 12 >= cr.pr.size()) continue;
                    if (cand.ubeams[u].mat == WOOD && cr.pr[u + 12] > hr) { hr = cr.pr[u + 12]; high_u = (int)u; }
                    int cnt = 0;
                    for (const auto& x : cand.ubeams)
                        if ((x.j1 == cand.ubeams[u].j1 && x.j2 == cand.ubeams[u].j2) ||
                            (x.j1 == cand.ubeams[u].j2 && x.j2 == cand.ubeams[u].j1)) cnt++;
                    if (cnt >= 2 && cand.ubeams[u].mat == WOOD && cr.pr[u + 12] < lr) { lr = cr.pr[u + 12]; low_u = (int)u; }
                }
                if (low_u >= 0 && high_u >= 0 && low_u != high_u) {
                    UBeam hb = cand.ubeams[high_u];
                    cand.ubeams.erase(cand.ubeams.begin() + low_u);
                    cand.ubeams.push_back(hb);
                }
            }

            Res nr = eval_state(cand, false);
            if (!nr.valid) continue;
            if (nr.score >= cr.score) {
                Res ex = eval_state(cand, true);
                if (ex.valid && (ex.score > cr.score || (ex.score == cr.score && ex.cost < cr.cost - 0.05))) {
                    cur = cand; cr = ex;
                    std::lock_guard<std::mutex> lk(mtx);
                    if (ex.score > best_sc || (ex.score == best_sc && ex.cost < best_cost - 0.05)) {
                        best_sc = ex.score; best_cost = ex.cost; best_st = cand;
                        std::cout << "[POLISH BEST] " << best_sc << " t (cost " << std::fixed << std::setprecision(2)
                                  << best_cost << ", beams " << cand.ubeams.size() << ")\n";
                        save_bridge(best_st, "polished.json");
                    }
                }
            }
        }
    };

    std::vector<std::thread> pool;
    for (int t = 0; t < 10; t++) pool.emplace_back(worker, t);
    for (auto& th : pool) th.join();
    std::cout << "Polish complete: " << best_sc << " t (" << best_cost << " coins)\n";
    return 0;
}
