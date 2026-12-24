#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

static constexpr int GX = 24, GY = 24, GZ = 10;
static constexpr int NCELLS = GX * GY * GZ;
static constexpr uint16_t CORE_CELL = 6000;

inline int cell_idx(int x, int y, int z) { return (z * GY + y) * GX + x; }
inline void idx_coords(int idx, int &x, int &y, int &z) {
    x = idx % GX; y = (idx / GX) % GY; z = idx / (GX * GY);
}
inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}
inline bool is_forbidden_ground(int x, int y, int z) {
    return z == 0 && x >= 9 && x <= 14 && y >= 9 && y <= 14;
}
inline bool is_on_core_top(int x, int y, int z) {
    return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12);
}

enum BlockType : uint8_t { NONE = 0, WOOD = 1, STONE = 2, IRON = 3 };
static constexpr int BLOCK_COST[4] = {0, 1, 3, 14};
static constexpr int BLOCK_HP[4] = {0, 30, 80, 240};

struct BlockSpec { int x, y, z, idx; BlockType type; };
enum ShotKind : uint8_t { BOULDER = 0, FIREPOT = 1, RAM = 2 };
struct PreShot { ShotKind kind; int dmg; uint32_t offset; uint16_t len; };
struct PreWave { std::vector<PreShot> shots; };
struct PreSiege { PreWave waves[40]; std::vector<uint16_t> path_pool; };

static void sample_edge(std::mt19937_64 &rng, double &x0, double &y0) {
    std::uniform_int_distribution<int> ed(0, 3);
    std::uniform_real_distribution<double> pd(0.5, 23.5);
    int e = ed(rng); double p = pd(rng);
    if (e == 0) { x0 = 0.0; y0 = p; }
    else if (e == 1) { x0 = 24.0; y0 = p; }
    else if (e == 2) { x0 = p; y0 = 0.0; }
    else { x0 = p; y0 = 24.0; }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double h_mid, std::vector<uint16_t> &out) {
    out.clear();
    double vx = xt - x0, vy = yt - y0, a = 3.0 - 4.0 * h_mid, b = 4.0 * h_mid - 2.5, c = 0.5;
    double t_end = (-b - std::sqrt(std::max(0.0, b * b - 4.0 * a * c))) / (2.0 * a);
    std::vector<double> ts; ts.reserve(80); ts.push_back(0.0); ts.push_back(t_end);
    if (std::abs(vx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / vx; if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t); }
    if (std::abs(vy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / vy; if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t); }
    for (int k = 1; k <= 10; ++k) {
        double d = b * b - 4.0 * a * (c - k);
        if (d > 0.0) {
            double sd = std::sqrt(d), t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts.push_back(t1);
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts.push_back(t2);
        }
    }
    std::sort(ts.begin(), ts.end());
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + vx * tm), iy = (int)std::floor(y0 + vy * tm), iz = (int)std::floor((a * tm + b) * tm + c);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) { if (tm > 1e-6) break; continue; }
        if (iz < 0 || iz >= GZ) continue;
        if (is_core(ix, iy, iz)) { out.push_back(CORE_CELL); break; }
        uint16_t cid = (uint16_t)cell_idx(ix, iy, iz);
        if (out.empty() || out.back() != cid) out.push_back(cid);
    }
}

static void trace_ram(double x0, double y0, double xt, double yt, std::vector<uint16_t> &out) {
    out.clear();
    double vx = xt - x0, vy = yt - y0;
    std::vector<double> ts = {0.0, 1.0};
    if (std::abs(vx) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - x0) / vx; if (t > 1e-12 && t < 1.0 - 1e-12) ts.push_back(t); }
    if (std::abs(vy) > 1e-12) for (int k = 0; k <= 24; ++k) { double t = (k - y0) / vy; if (t > 1e-12 && t < 1.0 - 1e-12) ts.push_back(t); }
    std::sort(ts.begin(), ts.end());
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + vx * tm), iy = (int)std::floor(y0 + vy * tm);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) continue;
        if (is_core(ix, iy, 0)) { out.push_back(CORE_CELL); break; }
        uint16_t cid = (uint16_t)cell_idx(ix, iy, 0);
        if (out.empty() || out.back() != cid) out.push_back(cid);
    }
}

static PreSiege generate_siege(uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> hd(3.0, 9.0), rt(11.1, 12.9);
    std::normal_distribution<double> eb(0.0, 1.6), ef(0.0, 2.4);
    PreSiege sg; sg.path_pool.reserve(40000); std::vector<uint16_t> tmp;
    for (int w = 1; w <= 40; ++w) {
        auto &pw = sg.waves[w - 1];
        int nb = 4 + w, nf = (w % 2 == 0) ? w : 0, nr = (w % 3 == 0) ? 2 : 0;
        std::vector<ShotKind> ks;
        for (int i = 0; i < nb; ++i) ks.push_back(BOULDER);
        for (int i = 0; i < nf; ++i) ks.push_back(FIREPOT);
        std::shuffle(ks.begin(), ks.end(), rng);
        for (ShotKind k : ks) {
            double x0, y0; sample_edge(rng, x0, y0);
            double hm = hd(rng);
            double xt = 12.0 + (k == BOULDER ? eb(rng) : ef(rng));
            double yt = 12.0 + (k == BOULDER ? eb(rng) : ef(rng));
            trace_parabola(x0, y0, xt, yt, hm, tmp);
            pw.shots.push_back({k, (k == BOULDER) ? (60 + 6 * w) : 0, (uint32_t)sg.path_pool.size(), (uint16_t)tmp.size()});
            sg.path_pool.insert(sg.path_pool.end(), tmp.begin(), tmp.end());
        }
        for (int i = 0; i < nr; ++i) {
            double x0, y0; sample_edge(rng, x0, y0);
            trace_ram(x0, y0, rt(rng), rt(rng), tmp);
            pw.shots.push_back({RAM, 200 + 20 * w, (uint32_t)sg.path_pool.size(), (uint16_t)tmp.size()});
            sg.path_pool.insert(sg.path_pool.end(), tmp.begin(), tmp.end());
        }
    }
    return sg;
}

struct CellNeighbors { int up, down, side[4], fire_nb[6]; bool is_support_root; } NB[NCELLS];
static void init_neighbors() {
    for (int z = 0; z < GZ; ++z)
        for (int y = 0; y < GY; ++y)
            for (int x = 0; x < GX; ++x) {
                int id = cell_idx(x, y, z);
                NB[id].up = (z + 1 < GZ) ? cell_idx(x, y, z + 1) : -1;
                NB[id].down = (z - 1 >= 0) ? cell_idx(x, y, z - 1) : -1;
                NB[id].side[0] = (x + 1 < GX) ? cell_idx(x + 1, y, z) : -1;
                NB[id].side[1] = (x - 1 >= 0) ? cell_idx(x - 1, y, z) : -1;
                NB[id].side[2] = (y + 1 < GY) ? cell_idx(x, y + 1, z) : -1;
                NB[id].side[3] = (y - 1 >= 0) ? cell_idx(x, y - 1, z) : -1;
                NB[id].fire_nb[0] = NB[id].up;
                for (int s = 0; s < 4; ++s) NB[id].fire_nb[1 + s] = NB[id].side[s];
                NB[id].fire_nb[5] = NB[id].down;
                NB[id].is_support_root = (z == 0) || is_on_core_top(x, y, z);
            }
}

struct SimState {
    uint8_t btype[NCELLS];
    int16_t hp[NCELLS];
    uint8_t dist[NCELLS];
    int q0[NCELLS], q1[NCELLS], q2[NCELLS];
    const std::vector<int> *nonroot_cells = nullptr;
    const std::vector<int> *root_cells = nullptr;

    inline bool could_affect_support(int cid) const {
        if (nonroot_cells->empty()) return false;
        int up = NB[cid].up;
        if (up != -1 && btype[up] != NONE && !NB[up].is_support_root) return true;
        for (int s = 0; s < 4; ++s) {
            int v = NB[cid].side[s];
            if (v != -1 && btype[v] != NONE && !NB[v].is_support_root) return true;
        }
        return false;
    }

    void enforce_support() {
        if (nonroot_cells->empty()) return;
        int n0 = 0, n1 = 0, n2 = 0;
        for (int id : *root_cells) if (btype[id] != NONE) { dist[id] = 0; q0[n0++] = id; }
        for (int id : *nonroot_cells) if (btype[id] != NONE) dist[id] = 99;
        for (int i = 0; i < n0; ++i) {
            int u = q0[i], up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 0) { dist[up] = 0; q0[n0++] = up; }
            for (int s = 0; s < 4; ++s) { int v = NB[u].side[s]; if (v != -1 && btype[v] != NONE && dist[v] > 1) { dist[v] = 1; q1[n1++] = v; } }
        }
        for (int i = 0; i < n1; ++i) {
            int u = q1[i]; if (dist[u] != 1) continue;
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 1) { dist[up] = 1; q1[n1++] = up; }
            for (int s = 0; s < 4; ++s) { int v = NB[u].side[s]; if (v != -1 && btype[v] != NONE && dist[v] > 2) { dist[v] = 2; q2[n2++] = v; } }
        }
        for (int i = 0; i < n2; ++i) {
            int u = q2[i]; if (dist[u] != 2) continue;
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 2) { dist[up] = 2; q2[n2++] = up; }
        }
        for (int id : *nonroot_cells) if (btype[id] != NONE && dist[id] > 2) { btype[id] = NONE; hp[id] = 0; }
    }
};

struct EvalRes { bool valid = false; int cost = 0; double avg = 0, b_die = 0, r_die = 0, coins_end = 0, burned = 0; };

struct ParallelEvaluator {
    static constexpr int NT = 10;
    struct ThreadAcc { long long sum_w = 0; int bd = 0, rd = 0; long long cl = 0, brn = 0; };
    std::vector<std::thread> workers;
    std::vector<ThreadAcc> acc;
    std::vector<SimState> states;
    const std::vector<BlockSpec> *cur_blocks = nullptr;
    const std::vector<PreSiege> *cur_sieges = nullptr;
    std::vector<int> active_roots, nonroots;
    int cur_cost = 0;
    std::atomic<uint64_t> gen{0};
    std::atomic<int> done_cnt{0};
    std::atomic<bool> stop{false};

    ParallelEvaluator() : acc(NT), states(NT) {
        for (int t = 0; t < NT; ++t) {
            for (int i = 0; i < NCELLS; ++i) { states[t].btype[i] = NONE; states[t].hp[i] = 0; }
            if (t > 0) {
                workers.emplace_back([this, t]() {
                    uint64_t my_gen = 0;
                    while (true) {
                        while (gen.load(std::memory_order_acquire) == my_gen) {
                            if (stop.load(std::memory_order_relaxed)) return;
                            std::this_thread::yield();
                        }
                        my_gen++;
                        if (stop.load(std::memory_order_relaxed)) return;
                        run_slice(t);
                        done_cnt.fetch_add(1, std::memory_order_release);
                    }
                });
            }
        }
    }
    ~ParallelEvaluator() { stop.store(true); gen.fetch_add(1); for (auto &w : workers) w.join(); }

    void run_slice(int tid) {
        auto &st = states[tid];
        st.root_cells = &active_roots; st.nonroot_cells = &nonroots;
        const auto &blocks = *cur_blocks; const auto &sieges = *cur_sieges;
        int N = (int)sieges.size(), s0 = (N * tid) / NT, s1 = (N * (tid + 1)) / NT;
        ThreadAcc a{};
        for (int si = s0; si < s1; ++si) {
            const auto &sg = sieges[si];
            for (const auto &b : blocks) { st.btype[b.idx] = b.type; st.hp[b.idx] = BLOCK_HP[b.type]; }
            int coins = 1000 - cur_cost, core_hp = 100, surv = 0; bool dead = false;
            for (int w = 0; w < 40 && !dead; ++w) {
                for (const auto &ps : sg.waves[w].shots) {
                    const uint16_t *path = sg.path_pool.data() + ps.offset;
                    if (ps.kind == FIREPOT) {
                        for (int i = 0; i < ps.len; ++i) {
                            uint16_t cid = path[i]; if (cid == CORE_CELL) break;
                            if (st.btype[cid] != NONE) {
                                if (st.btype[cid] == WOOD) {
                                    int q[8], cnt = 0; q[cnt++] = cid; st.btype[cid] = NONE; st.hp[cid] = 0;
                                    bool need_sup = st.could_affect_support(cid);
                                    for (int qi = 0; qi < cnt && cnt < 8; ++qi) {
                                        int u = q[qi];
                                        for (int d = 0; d < 6; ++d) {
                                            int v = NB[u].fire_nb[d];
                                            if (v != -1 && st.btype[v] == WOOD) {
                                                st.btype[v] = NONE; st.hp[v] = 0; q[cnt++] = v;
                                                if (!need_sup && st.could_affect_support(v)) need_sup = true;
                                                if (cnt == 8) break;
                                            }
                                        }
                                    }
                                    a.brn += cnt;
                                    if (need_sup) st.enforce_support();
                                }
                                break;
                            }
                        }
                    } else {
                        int dmg = ps.dmg;
                        for (int i = 0; i < ps.len && dmg > 0; ++i) {
                            uint16_t cid = path[i];
                            if (cid == CORE_CELL) {
                                core_hp -= dmg; dmg = 0;
                                if (core_hp <= 0) { dead = true; if (ps.kind == BOULDER) a.bd++; else a.rd++; }
                                break;
                            }
                            if (st.btype[cid] != NONE) {
                                if (st.hp[cid] > dmg) { st.hp[cid] -= (int16_t)dmg; dmg = 0; break; }
                                else {
                                    dmg -= st.hp[cid]; st.btype[cid] = NONE; st.hp[cid] = 0;
                                    if (st.could_affect_support(cid)) st.enforce_support();
                                }
                            }
                        }
                        if (dead) break;
                    }
                }
                if (!dead) {
                    surv++;
                    for (const auto &b : blocks) {
                        if (st.btype[b.idx] == NONE && coins >= BLOCK_COST[b.type]) {
                            if (NB[b.idx].is_support_root || (NB[b.idx].down != -1 && st.btype[NB[b.idx].down] != NONE)) {
                                coins -= BLOCK_COST[b.type];
                                st.btype[b.idx] = b.type; st.hp[b.idx] = BLOCK_HP[b.type];
                            }
                        }
                    }
                }
            }
            for (const auto &b : blocks) { st.btype[b.idx] = NONE; st.hp[b.idx] = 0; }
            a.sum_w += surv; a.cl += coins;
        }
        acc[tid] = a;
    }

    EvalRes eval(const std::vector<BlockSpec> &blocks, const std::vector<PreSiege> &sieges) {
        EvalRes res;
        uint8_t seen[NCELLS] = {0};
        std::vector<int> all_roots;
        nonroots.clear(); active_roots.clear();
        auto &st0 = states[0];
        for (const auto &b : blocks) {
            if (b.x < 0 || b.x >= GX || b.y < 0 || b.y >= GY || b.z < 0 || b.z >= GZ ||
                is_core(b.x, b.y, b.z) || is_forbidden_ground(b.x, b.y, b.z) || b.type == NONE || seen[b.idx]) {
                for (const auto &bb : blocks) { st0.btype[bb.idx] = NONE; st0.hp[bb.idx] = 0; }
                return res;
            }
            seen[b.idx] = 1; res.cost += BLOCK_COST[b.type];
            st0.btype[b.idx] = b.type; st0.hp[b.idx] = BLOCK_HP[b.type];
            if (NB[b.idx].is_support_root) all_roots.push_back(b.idx);
            else nonroots.push_back(b.idx);
        }
        if (res.cost > 1000) {
            for (const auto &bb : blocks) { st0.btype[bb.idx] = NONE; st0.hp[bb.idx] = 0; }
            return res;
        }
        for (int id : all_roots) {
            int up = NB[id].up;
            bool useful = (up != -1 && seen[up]);
            if (!useful) for (int s = 0; s < 4; ++s) { int v = NB[id].side[s]; if (v != -1 && seen[v] && !NB[v].is_support_root) { useful = true; break; } }
            if (useful) active_roots.push_back(id);
        }
        st0.root_cells = &active_roots; st0.nonroot_cells = &nonroots;
        st0.enforce_support();
        bool ok = true;
        for (const auto &b : blocks) if (st0.btype[b.idx] == NONE) { ok = false; break; }
        for (const auto &b : blocks) { st0.btype[b.idx] = NONE; st0.hp[b.idx] = 0; }
        if (!ok) return res;
        res.valid = true;

        cur_blocks = &blocks; cur_sieges = &sieges; cur_cost = res.cost;
        done_cnt.store(0, std::memory_order_relaxed);
        gen.fetch_add(1, std::memory_order_release);
        run_slice(0);
        while (done_cnt.load(std::memory_order_acquire) < NT - 1) std::this_thread::yield();

        long long sw = 0, cl = 0, brn = 0; int bd = 0, rd = 0;
        for (int t = 0; t < NT; ++t) { sw += acc[t].sum_w; cl += acc[t].cl; brn += acc[t].brn; bd += acc[t].bd; rd += acc[t].rd; }
        double n = (double)sieges.size();
        res.avg = sw / n; res.b_die = bd / n; res.r_die = rd / n; res.coins_end = cl / n; res.burned = brn / n;
        return res;
    }
};

static bool load_json(const std::string &path, std::vector<BlockSpec> &blocks) {
    std::ifstream f(path); if (!f) return false;
    std::stringstream ss; ss << f.rdbuf(); std::string s = ss.str();
    blocks.clear();
    size_t pos = s.find('[');
    while (pos != std::string::npos) {
        size_t ob = s.find('{', pos); if (ob == std::string::npos) break;
        size_t cb = s.find('}', ob); if (cb == std::string::npos) break;
        std::string obj = s.substr(ob, cb - ob + 1); pos = cb + 1;
        auto gi = [&](const char *k) { return std::stoi(obj.substr(obj.find(':', obj.find(k)) + 1)); };
        int x = gi("\"x\""), y = gi("\"y\""), z = gi("\"z\"");
        BlockType bt = (obj.find("\"wood\"") != std::string::npos) ? WOOD : (obj.find("\"stone\"") != std::string::npos ? STONE : IRON);
        blocks.push_back({x, y, z, cell_idx(x, y, z), bt});
    }
    return !blocks.empty();
}

static void save_json(const std::string &path, const std::vector<BlockSpec> &blocks) {
    std::ofstream f(path);
    f << "{\"blocks\": [\n";
    for (size_t i = 0; i < blocks.size(); ++i) {
        const char *tn = (blocks[i].type == WOOD) ? "wood" : (blocks[i].type == STONE ? "stone" : "iron");
        f << "  {\"x\": " << blocks[i].x << ", \"y\": " << blocks[i].y << ", \"z\": " << blocks[i].z
          << ", \"type\": \"" << tn << "\"}" << (i + 1 < blocks.size() ? "," : "") << "\n";
    }
    f << "]}\n";
}

// C4 4-fold rotational orbits! Every cell (x,y,z) in quadrant x in 0..11, y in 0..11 maps to 4 rotated cells:
// (x,y), (23-y, x), (23-x, 23-y), (y, 23-x)!
// Wait: because (x+y) and (23-y+x) have OPPOSITE parity (23 is odd!), rotating (x,y) by 90 degrees flips parity!
// So EVERY C4 orbit has 2 even-parity cells and 2 odd-parity cells — AND a single pure BlockType (NONE, WOOD, STONE, IRON) on a C4 orbit costs ONLY 4*cost (4 coins for WOOD, 12 for STONE) AND can ITSELF create a perfect checkerboard across adjacent C4 orbits `(x,y)` vs `(x+1,y)`!!
// THINK ABOUT THAT!!
// In C4 symmetry, (10, 11) and (11, 10) are IN DIFFERENT C4 ORBITS!
// Look: rotate (10, 11) -> (12, 10) -> (13, 12) -> (11, 13)! All 4 have (x+y) = 21, 22, 25, 24!
// Wait: (10, 11) and (11, 10) are SEPARATE C4 orbits, so C4 with pure {NONE, WOOD, STONE, IRON} ALREADY HAS 2x FINER CONTROL THAN D4 AND CAN BUILD SPIRAL / PINWHEEL / STAGGERED FIREBREAKS NATURALLY!
// Plus we can STILL include C4_CHECKER ((x+y+z)%2==0 ? WOOD : STONE) and C4_WOOD_EVEN ((x+y+z)%2==0 ? WOOD : NONE)!

struct C4Orbit {
    int qx, qy, z; // qx in 0..11, qy in 0..11
    int cells[4];
};

enum C4State : uint8_t {
    C_NONE = 0,
    C_WOOD = 1,
    C_STONE = 2,
    C_CHECKER0 = 3,
    C_CHECKER1 = 4,
    C_WEVEN = 5,
    C_WODD = 6,
    C_IRON = 7
};

int main(int argc, char **argv) {
    auto t_start = std::chrono::steady_clock::now();
    auto elapsed = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count(); };
    double max_sec = (argc >= 2) ? std::stod(argv[1]) : 50.0;

    init_neighbors();
    ParallelEvaluator pool;

    std::vector<PreSiege> train_sg, val_sg;
    train_sg.reserve(900); val_sg.reserve(4000);
    for (int i = 0; i < 900; ++i) train_sg.push_back(generate_siege(610000 + i));
    for (int i = 0; i < 4000; ++i) val_sg.push_back(generate_siege(950000 + i));

    // Evaluate all existing candidate json files on 4000 validation sieges to pick the true starting champion!
    std::vector<std::string> cands = {"fort.json", "cand1.json", "best_opt3.json", "seed3_0.json", "seed3_1.json", "seed3_2.json", "seed3_3.json"};
    double best_init_val = -1.0;
    std::vector<BlockSpec> start_blocks;
    std::string start_name = "";
    for (const auto &fn : cands) {
        std::vector<BlockSpec> b;
        if (load_json(fn, b)) {
            auto r = pool.eval(b, val_sg);
            std::cout << std::setw(16) << fn << ": valid=" << r.valid << " cost=" << std::setw(4) << r.cost
                      << " VAL(4000)=" << std::fixed << std::setprecision(4) << r.avg
                      << " (b=" << std::setprecision(2) << r.b_die << " r=" << r.r_die
                      << " end$=" << std::setprecision(1) << r.coins_end << " brn=" << r.burned << ")\n";
            if (r.valid && r.avg > best_init_val) {
                best_init_val = r.avg;
                start_blocks = b;
                start_name = fn;
            }
        }
    }
    std::cout << "Selected base champion: " << start_name << " (VAL=" << std::setprecision(4) << best_init_val << ")\n";

    // Build C4 orbits (qx in 0..11, qy in 0..11, z in 0..9)
    std::vector<C4Orbit> orbits;
    int orb_map[12][12][10];
    for (int x = 0; x < 12; ++x) for (int y = 0; y < 12; ++y) for (int z = 0; z < 10; ++z) orb_map[x][y][z] = -1;
    for (int z = 0; z < GZ; ++z) {
        for (int qx = 0; qx < 12; ++qx) {
            for (int qy = 0; qy < 12; ++qy) {
                if (is_core(qx, qy, z) || is_forbidden_ground(qx, qy, z)) continue;
                double d = std::hypot(11.5 - qx, 11.5 - qy);
                if (z >= 1 && d > 6.8) continue;
                C4Orbit ob{qx, qy, z, {
                    cell_idx(qx, qy, z),
                    cell_idx(23 - qy, qx, z),
                    cell_idx(23 - qx, 23 - qy, z),
                    cell_idx(qy, 23 - qx, z)
                }};
                orb_map[qx][qy][z] = (int)orbits.size();
                orbits.push_back(ob);
            }
        }
    }
    std::cout << "C4 Orbits: " << orbits.size() << "\n";

    // Project start_blocks into C4 grid + delta_prio!
    BlockType init_grid[NCELLS] = {NONE};
    for (const auto &b : start_blocks) init_grid[b.idx] = b.type;

    std::vector<C4State> cur(orbits.size(), C_NONE);
    std::vector<int> delta_prio(orbits.size(), 20);
    for (size_t i = 0; i < orbits.size(); ++i) {
        int c[4] = {0};
        int pw[2] = {0};
        for (int k = 0; k < 4; ++k) {
            int cid = orbits[i].cells[k];
            BlockType bt = init_grid[cid];
            c[bt]++;
            int x, y, z; idx_coords(cid, x, y, z);
            if (bt == WOOD) pw[(x + y + z) & 1]++;
        }
        if (c[IRON] >= 2) cur[i] = C_IRON;
        else if (c[WOOD] > 0 && c[STONE] > 0) cur[i] = (pw[0] >= pw[1]) ? C_CHECKER0 : C_CHECKER1;
        else if (c[STONE] >= 2) cur[i] = C_STONE;
        else if (c[WOOD] == 4) cur[i] = C_WOOD;
        else if (c[WOOD] > 0) cur[i] = (pw[0] >= pw[1]) ? C_WEVEN : C_WODD;

        double d = std::hypot(11.5 - orbits[i].qx, 11.5 - orbits[i].qy);
        delta_prio[i] = (orbits[i].qx == 11 && orbits[i].qy == 11) ? 2 : (10 + (int)(d * 8.0));
    }

    auto build_c4 = [&](const std::vector<C4State> &st, const std::vector<int> &dprio) {
        BlockType grid[NCELLS] = {NONE};
        int eff_p[NCELLS] = {0};
        // Orbits are ordered by z ascending (0..9)! So when we compute eff_p in z=0..9 order, z-1 is ALREADY computed!
        std::vector<std::tuple<int, int, int>> ord;
        ord.reserve(550);
        for (size_t i = 0; i < orbits.size(); ++i) {
            C4State cs = st[i];
            int dp = std::max(1, dprio[i]);
            for (int k = 0; k < 4; ++k) {
                int cid = orbits[i].cells[k];
                int x, y, z; idx_coords(cid, x, y, z);
                int base_p = (NB[cid].is_support_root) ? 0 : eff_p[NB[cid].down];
                eff_p[cid] = base_p + dp;
                if (cs == C_NONE) continue;
                int par = (x + y + z) & 1;
                BlockType bt = NONE;
                if (cs == C_WOOD) bt = WOOD;
                else if (cs == C_STONE) bt = STONE;
                else if (cs == C_IRON) bt = IRON;
                else if (cs == C_CHECKER0) bt = (par == 0) ? WOOD : STONE;
                else if (cs == C_CHECKER1) bt = (par == 1) ? WOOD : STONE;
                else if (cs == C_WEVEN) bt = (par == 0) ? WOOD : NONE;
                else if (cs == C_WODD) bt = (par == 1) ? WOOD : NONE;
                if (bt != NONE) {
                    grid[cid] = bt;
                    ord.emplace_back(eff_p[cid], z, cid);
                }
            }
        }
        std::sort(ord.begin(), ord.end());
        std::vector<BlockSpec> out;
        out.reserve(ord.size());
        for (auto [p, z, cid] : ord) {
            int x, y, zz; idx_coords(cid, x, y, zz);
            out.push_back({x, y, zz, cid, grid[cid]});
        }
        return out;
    };

    auto best_r = pool.eval(build_c4(cur, delta_prio), train_sg);
    double best_avg = best_r.valid ? best_r.avg : -1.0;
    auto best_cur = cur;
    auto best_dp = delta_prio;
    std::cout << "C4 projected train(900)=" << std::setprecision(4) << best_avg << " cost=" << best_r.cost << "\n";

    std::mt19937_64 rng(20261222);

    // Coordinate sweeps over C4 orbits (only 4 cells per orbit = surgical precision!)
    for (int sw = 0; sw < 4 && elapsed() < max_sec * 0.6; ++sw) {
        std::vector<size_t> ord(orbits.size());
        for (size_t i = 0; i < orbits.size(); ++i) ord[i] = i;
        std::shuffle(ord.begin(), ord.end(), rng);
        int imp = 0;
        for (size_t oi : ord) {
            if (elapsed() > max_sec * 0.65) break;
            C4State orig = cur[oi], bos = orig;
            for (int s = 0; s < 8; ++s) {
                C4State cand = (C4State)s;
                if (cand == orig) continue;
                cur[oi] = cand;
                auto r = pool.eval(build_c4(cur, delta_prio), train_sg);
                if (r.valid && r.avg > best_avg + 1e-6) {
                    best_avg = r.avg; bos = cand; best_r = r; best_cur = cur; imp++;
                }
            }
            cur[oi] = bos;
        }
        std::cout << "C4 sweep " << sw << " (" << std::setprecision(1) << elapsed() << "s): imp=" << imp
                  << " cost=" << best_r.cost << " train(900)=" << std::setprecision(4) << best_avg
                  << " (b=" << std::setprecision(2) << best_r.b_die << " r=" << best_r.r_die
                  << " end$=" << std::setprecision(1) << best_r.coins_end << ")\n";
        if (imp == 0) break;
    }

    // Coupled 2-orbit swaps & SA
    cur = best_cur;
    std::uniform_int_distribution<size_t> od(0, orbits.size() - 1);
    std::uniform_int_distribution<int> sd(0, 7);
    int pair_imp = 0;
    while (elapsed() < max_sec * 0.82) {
        size_t o1 = od(rng), o2 = od(rng);
        C4State old1 = cur[o1], old2 = cur[o2];
        cur[o1] = (C4State)sd(rng);
        if (o2 != o1) cur[o2] = (C4State)sd(rng);
        if (cur[o1] == old1 && cur[o2] == old2) continue;
        auto r = pool.eval(build_c4(cur, delta_prio), train_sg);
        if (r.valid && r.avg > best_avg + 1e-6) {
            best_avg = r.avg; best_r = r; best_cur = cur; pair_imp++;
        } else {
            cur[o1] = old1; cur[o2] = old2;
        }
    }
    cur = best_cur;
    std::cout << "C4 pair swaps (" << std::setprecision(1) << elapsed() << "s): imp=" << pair_imp
              << " cost=" << best_r.cost << " train(900)=" << std::setprecision(4) << best_avg << "\n";

    // 3D DAG Repair Priority optimization!
    std::vector<size_t> active_orbs;
    for (size_t i = 0; i < orbits.size(); ++i) if (cur[i] != C_NONE) active_orbs.push_back(i);
    int dp_imp = 0;
    if (!active_orbs.empty()) {
        std::uniform_int_distribution<size_t> aod(0, active_orbs.size() - 1);
        while (elapsed() < max_sec * 0.96) {
            size_t oi = active_orbs[aod(rng)];
            int old_dp = delta_prio[oi];
            delta_prio[oi] = 1 + (rng() % 150);
            auto r = pool.eval(build_c4(cur, delta_prio), train_sg);
            if (r.valid && r.avg > best_avg + 1e-6) {
                best_avg = r.avg; best_r = r; best_dp = delta_prio; dp_imp++;
            } else {
                delta_prio[oi] = old_dp;
            }
        }
    }
    std::cout << "3D DAG prio polish (" << std::setprecision(1) << elapsed() << "s): imp=" << dp_imp
              << " train(900)=" << std::setprecision(4) << best_avg << "\n";

    auto final_blocks = build_c4(best_cur, best_dp);
    auto final_val = pool.eval(final_blocks, val_sg);
    std::cout << "\nFINAL C4 VAL(4000): " << std::setprecision(4) << final_val.avg
              << " vs base VAL(4000): " << best_init_val
              << " | cost=" << final_val.cost << " blocks=" << final_blocks.size()
              << " | b_die=" << std::setprecision(3) << final_val.b_die << " r_die=" << final_val.r_die
              << " | end$=" << std::setprecision(1) << final_val.coins_end
              << " | burned=" << final_val.burned << "\n";

    save_json("best_opt4.json", final_blocks);
    if (final_val.valid && final_val.avg >= best_init_val) {
        save_json("champion.json", final_blocks);
        std::cout << "WROTE NEW CHAMPION (best_opt4)!\n";
    } else {
        save_json("champion.json", start_blocks);
        std::cout << "KEPT BASE CHAMPION (" << start_name << ")!\n";
    }
    return 0;
}
