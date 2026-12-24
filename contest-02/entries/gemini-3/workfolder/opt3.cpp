#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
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
        for (int id : *root_cells) {
            if (btype[id] != NONE) { dist[id] = 0; q0[n0++] = id; }
        }
        for (int id : *nonroot_cells) {
            if (btype[id] != NONE) dist[id] = 99;
        }
        for (int i = 0; i < n0; ++i) {
            int u = q0[i], up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 0) { dist[up] = 0; q0[n0++] = up; }
            for (int s = 0; s < 4; ++s) {
                int v = NB[u].side[s];
                if (v != -1 && btype[v] != NONE && dist[v] > 1) { dist[v] = 1; q1[n1++] = v; }
            }
        }
        for (int i = 0; i < n1; ++i) {
            int u = q1[i]; if (dist[u] != 1) continue;
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 1) { dist[up] = 1; q1[n1++] = up; }
            for (int s = 0; s < 4; ++s) {
                int v = NB[u].side[s];
                if (v != -1 && btype[v] != NONE && dist[v] > 2) { dist[v] = 2; q2[n2++] = v; }
            }
        }
        for (int i = 0; i < n2; ++i) {
            int u = q2[i]; if (dist[u] != 2) continue;
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 2) { dist[up] = 2; q2[n2++] = up; }
        }
        for (int id : *nonroot_cells) {
            if (btype[id] != NONE && dist[id] > 2) { btype[id] = NONE; hp[id] = 0; }
        }
    }
};

struct EvalRes { bool valid = false; int cost = 0; double avg = 0, b_die = 0, r_die = 0, coins_end = 0, burned = 0; };

// Persistent lock-free-spin / barrier parallel evaluator!
struct ParallelEvaluator {
    static constexpr int NT = 10;
    struct ThreadAcc { long long sum_w = 0; int bd = 0, rd = 0; long long cl = 0, brn = 0; };
    std::vector<std::thread> workers;
    std::vector<ThreadAcc> acc;
    std::vector<SimState> states;

    const std::vector<BlockSpec> *cur_blocks = nullptr;
    const std::vector<PreSiege> *cur_sieges = nullptr;
    std::vector<int> active_roots;
    std::vector<int> nonroots;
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
    ~ParallelEvaluator() {
        stop.store(true);
        gen.fetch_add(1);
        for (auto &w : workers) w.join();
    }

    void run_slice(int tid) {
        auto &st = states[tid];
        st.root_cells = &active_roots;
        st.nonroot_cells = &nonroots;
        const auto &blocks = *cur_blocks;
        const auto &sieges = *cur_sieges;
        int N = (int)sieges.size();
        int s0 = (N * tid) / NT, s1 = (N * (tid + 1)) / NT;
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
        nonroots.clear();
        active_roots.clear();
        auto &st0 = states[0];

        for (const auto &b : blocks) {
            if (b.x < 0 || b.x >= GX || b.y < 0 || b.y >= GY || b.z < 0 || b.z >= GZ) {
                for (const auto &bb : blocks) { st0.btype[bb.idx] = NONE; st0.hp[bb.idx] = 0; }
                return res;
            }
            if (is_core(b.x, b.y, b.z) || is_forbidden_ground(b.x, b.y, b.z) || b.type == NONE || seen[b.idx]) {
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
            if (!useful) {
                for (int s = 0; s < 4; ++s) {
                    int v = NB[id].side[s];
                    if (v != -1 && seen[v] && !NB[v].is_support_root) { useful = true; break; }
                }
            }
            if (useful) active_roots.push_back(id);
        }
        st0.root_cells = &active_roots;
        st0.nonroot_cells = &nonroots;
        st0.enforce_support();
        bool ok = true;
        for (const auto &b : blocks) if (st0.btype[b.idx] == NONE) { ok = false; break; }
        for (const auto &b : blocks) { st0.btype[b.idx] = NONE; st0.hp[b.idx] = 0; }
        if (!ok) return res;
        res.valid = true;

        cur_blocks = &blocks;
        cur_sieges = &sieges;
        cur_cost = res.cost;
        done_cnt.store(0, std::memory_order_relaxed);
        gen.fetch_add(1, std::memory_order_release);
        run_slice(0);
        while (done_cnt.load(std::memory_order_acquire) < NT - 1) std::this_thread::yield();

        long long sw = 0, cl = 0, brn = 0; int bd = 0, rd = 0;
        for (int t = 0; t < NT; ++t) {
            sw += acc[t].sum_w; cl += acc[t].cl; brn += acc[t].brn; bd += acc[t].bd; rd += acc[t].rd;
        }
        double n = (double)sieges.size();
        res.avg = sw / n; res.b_die = bd / n; res.r_die = rd / n; res.coins_end = cl / n; res.burned = brn / n;
        return res;
    }
};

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

struct Orbit { int rx, ry, z; std::vector<int> cells; };

enum OrbitState : uint8_t {
    O_NONE = 0,
    O_WOOD = 1,
    O_CHECKER_WS0 = 2,
    O_CHECKER_WS1 = 3,
    O_WOOD_EVEN = 4,
    O_WOOD_ODD = 5,
    O_STONE = 6,
    O_IRON = 7
};
static constexpr int NUM_OSTATES = 8;

static std::vector<BlockSpec> build_from_orbits(const std::vector<Orbit> &orbits,
                                                const std::vector<OrbitState> &state,
                                                const std::vector<int> &col_prio_orb,
                                                const int xy_to_orb2d[GX * GY]) {
    BlockType grid[NCELLS];
    for (int i = 0; i < NCELLS; ++i) grid[i] = NONE;
    std::vector<std::tuple<int, int, int>> ord;
    ord.reserve(600);

    for (size_t oi = 0; oi < orbits.size(); ++oi) {
        OrbitState os = state[oi];
        if (os == O_NONE) continue;
        for (int cid : orbits[oi].cells) {
            int x, y, z; idx_coords(cid, x, y, z);
            BlockType bt = NONE;
            int par = (x + y + z) & 1;
            if (os == O_WOOD) bt = WOOD;
            else if (os == O_STONE) bt = STONE;
            else if (os == O_IRON) bt = IRON;
            else if (os == O_CHECKER_WS0) bt = (par == 0) ? WOOD : STONE;
            else if (os == O_CHECKER_WS1) bt = (par == 1) ? WOOD : STONE;
            else if (os == O_WOOD_EVEN) bt = (par == 0) ? WOOD : NONE;
            else if (os == O_WOOD_ODD) bt = (par == 1) ? WOOD : NONE;
            if (bt != NONE) {
                grid[cid] = bt;
                int o2 = xy_to_orb2d[y * GX + x];
                ord.emplace_back(col_prio_orb[o2], z, cid);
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
}

int main() {
    init_neighbors();
    ParallelEvaluator pool;

    int xy_to_orb2d[GX * GY];
    int orb2d_id[12][12];
    int n_orb2d = 0;
    std::vector<int> col_prio_orb;
    for (int rx = 0; rx < 12; ++rx) {
        for (int ry = rx; ry < 12; ++ry) {
            orb2d_id[rx][ry] = n_orb2d;
            double d = std::hypot(11.5 - rx, 11.5 - ry);
            int p = (rx == 11 && ry == 11) ? 1 : (10 + (int)(d * 10.0));
            col_prio_orb.push_back(p);
            n_orb2d++;
        }
    }
    for (int y = 0; y < GY; ++y)
        for (int x = 0; x < GX; ++x) {
            int cx = std::min(x, 23 - x), cy = std::min(y, 23 - y);
            if (cx > cy) std::swap(cx, cy);
            xy_to_orb2d[y * GX + x] = orb2d_id[cx][cy];
        }

    std::vector<Orbit> orbits;
    int orb3d[12][12][10];
    for (int i = 0; i < 12; ++i) for (int j = 0; j < 12; ++j) for (int z = 0; z < 10; ++z) orb3d[i][j][z] = -1;
    for (int z = 0; z < GZ; ++z) {
        for (int rx = 0; rx < 12; ++rx) {
            for (int ry = rx; ry < 12; ++ry) {
                if (is_core(rx, ry, z) || is_forbidden_ground(rx, ry, z)) continue;
                double dist = std::hypot(11.5 - rx, 11.5 - ry);
                if (z >= 1 && dist > 7.2) continue;
                Orbit ob{rx, ry, z, {}};
                for (int x = 0; x < GX; ++x)
                    for (int y = 0; y < GY; ++y) {
                        int cx = std::min(x, 23 - x), cy = std::min(y, 23 - y);
                        if (cx > cy) std::swap(cx, cy);
                        if (cx == rx && cy == ry) ob.cells.push_back(cell_idx(x, y, z));
                    }
                orb3d[rx][ry][z] = (int)orbits.size();
                orbits.push_back(ob);
            }
        }
    }
    std::cout << "Orbits: " << orbits.size() << "\n";

    std::vector<PreSiege> train_sg, val_sg;
    train_sg.reserve(400); val_sg.reserve(2500);
    for (int i = 0; i < 400; ++i) train_sg.push_back(generate_siege(303000 + i));
    for (int i = 0; i < 2500; ++i) val_sg.push_back(generate_siege(800000 + i));

    std::vector<std::vector<OrbitState>> seeds(4, std::vector<OrbitState>(orbits.size(), O_NONE));

    // Seed 0: Ultra-lean Core Canopy + Goldilocks Sparse Wood Ram Field (starts ~320 coins -> builds up repair-efficiently!)
    for (size_t i = 0; i < orbits.size(); ++i) {
        int rx = orbits[i].rx, ry = orbits[i].ry, z = orbits[i].z;
        double d = std::hypot(11.5 - rx, 11.5 - ry);
        int cheb = std::max(11 - rx, 11 - ry);
        if (cheb == 0 && z >= 2 && z <= 5) seeds[0][i] = (z == 5) ? O_STONE : O_WOOD;
        if (cheb == 1 && z >= 2 && z <= 3) seeds[0][i] = O_STONE;
        if (cheb == 3 && ry >= 10 && z <= 2) seeds[0][i] = O_WOOD;
        if (z == 0 && d >= 6.0 && d <= 10.6) seeds[0][i] = O_WOOD_EVEN;
    }

    // Seed 1: Full Repairable Canopy (z=1 bridge across 9..14 + z=2..4 canopy + Goldilocks Wood Ram Rings, ~520 coins)
    for (size_t i = 0; i < orbits.size(); ++i) {
        int rx = orbits[i].rx, ry = orbits[i].ry, z = orbits[i].z;
        double d = std::hypot(11.5 - rx, 11.5 - ry);
        int cheb = std::max(11 - rx, 11 - ry);
        if (cheb == 3 && ry >= 9 && z <= 2) seeds[1][i] = O_STONE;
        if (z == 1 && rx >= 9 && ry >= 10) seeds[1][i] = O_STONE;
        if (cheb <= 2 && z >= 2 && z <= 4 && d <= 3.3) seeds[1][i] = (z == 4) ? O_STONE : O_CHECKER_WS0;
        if (z == 0 && d >= 6.2 && d <= 10.6) seeds[1][i] = O_WOOD_EVEN;
    }

    // Seed 2: cand1.json (our 9.40-wave fort!)
    {
        std::ifstream cf("cand1.json");
        if (cf) {
            std::stringstream ss; ss << cf.rdbuf(); std::string s = ss.str();
            int counts[500][4] = {{0}};
            int par_w[500][2] = {{0}};
            size_t pos = s.find('[');
            while (pos != std::string::npos) {
                size_t ob = s.find('{', pos); if (ob == std::string::npos) break;
                size_t cb = s.find('}', ob); if (cb == std::string::npos) break;
                std::string obj = s.substr(ob, cb - ob + 1); pos = cb + 1;
                auto gi = [&](const char *k) { return std::stoi(obj.substr(obj.find(':', obj.find(k)) + 1)); };
                int x = gi("\"x\""), y = gi("\"y\""), z = gi("\"z\"");
                int bt = (obj.find("\"wood\"") != std::string::npos) ? 1 : (obj.find("\"stone\"") != std::string::npos ? 2 : 3);
                int cx = std::min(x, 23 - x), cy = std::min(y, 23 - y);
                if (cx > cy) std::swap(cx, cy);
                int oid = orb3d[cx][cy][z];
                if (oid != -1) {
                    counts[oid][bt]++;
                    if (bt == 1) par_w[oid][(x + y + z) & 1]++;
                }
            }
            for (size_t i = 0; i < orbits.size(); ++i) {
                int w = counts[i][1], st = counts[i][2], ir = counts[i][3];
                if (ir > 0) seeds[2][i] = O_IRON;
                else if (w > 0 && st > 0) seeds[2][i] = (par_w[i][0] >= par_w[i][1]) ? O_CHECKER_WS0 : O_CHECKER_WS1;
                else if (st > 0) seeds[2][i] = O_STONE;
                else if (w > 0) {
                    if (w < (int)orbits[i].cells.size()) seeds[2][i] = (par_w[i][0] >= par_w[i][1]) ? O_WOOD_EVEN : O_WOOD_ODD;
                    else seeds[2][i] = O_WOOD;
                }
            }
        }
    }

    // Seed 3: Pure EMPTY start (only 4 wood blocks on top of core!) — let pure data-driven evolution invent from zero!
    for (size_t i = 0; i < orbits.size(); ++i) {
        if (orbits[i].rx == 11 && orbits[i].ry == 11 && orbits[i].z == 2) seeds[3][i] = O_STONE;
    }

    double global_best_val = -1.0;
    std::vector<BlockSpec> global_best_blocks;

    for (int sidx = 0; sidx < 4; ++sidx) {
        auto t0 = std::chrono::steady_clock::now();
        auto cur = seeds[sidx];
        auto prio = col_prio_orb;
        auto best_r = pool.eval(build_from_orbits(orbits, cur, prio, xy_to_orb2d), train_sg);
        double best_avg = best_r.valid ? best_r.avg : -1.0;
        auto best_cur = cur;
        std::cout << "\n=== SEED " << sidx << " start: cost=" << best_r.cost << " avg=" << best_avg << " ===\n";

        std::mt19937_64 rng(2026 + sidx * 777);

        for (int sw = 0; sw < 6; ++sw) {
            std::vector<size_t> ord(orbits.size());
            for (size_t i = 0; i < orbits.size(); ++i) ord[i] = i;
            std::shuffle(ord.begin(), ord.end(), rng);
            int imp = 0;
            for (size_t oi : ord) {
                OrbitState orig = cur[oi], bos = orig;
                for (int st = 0; st < NUM_OSTATES; ++st) {
                    OrbitState cand = (OrbitState)st;
                    if (cand == orig) continue;
                    cur[oi] = cand;
                    auto r = pool.eval(build_from_orbits(orbits, cur, prio, xy_to_orb2d), train_sg);
                    if (r.valid && r.avg > best_avg + 1e-6) {
                        best_avg = r.avg; bos = cand; best_r = r; best_cur = cur; imp++;
                    }
                }
                cur[oi] = bos;
            }
            std::cout << "  S" << sidx << " sw" << sw << ": imp=" << imp << " cost=" << best_r.cost
                      << " avg=" << std::fixed << std::setprecision(3) << best_avg
                      << " (b=" << best_r.b_die << " r=" << best_r.r_die << " end$=" << best_r.coins_end
                      << " brn=" << best_r.burned << ")\n";
            if (imp == 0) break;
        }

        // Simulated Annealing (3500 steps with 1-orbit and 2-orbit moves!)
        cur = best_cur;
        double sa_avg = best_avg;
        std::uniform_int_distribution<size_t> od(0, orbits.size() - 1);
        std::uniform_int_distribution<int> sd(0, NUM_OSTATES - 1);
        std::uniform_real_distribution<double> ud(0.0, 1.0);
        int sa_steps = 3500;
        for (int it = 0; it < sa_steps; ++it) {
            double T = 0.05 * std::pow(0.01, (double)it / sa_steps);
            bool two = (ud(rng) < 0.5);
            size_t o1 = od(rng), o2 = od(rng);
            OrbitState old1 = cur[o1], old2 = cur[o2];
            cur[o1] = (OrbitState)sd(rng);
            if (two && o2 != o1) cur[o2] = (OrbitState)sd(rng);
            if (cur[o1] == old1 && (!two || cur[o2] == old2)) continue;
            auto r = pool.eval(build_from_orbits(orbits, cur, prio, xy_to_orb2d), train_sg);
            if (r.valid && (r.avg >= sa_avg || ud(rng) < std::exp((r.avg - sa_avg) / T))) {
                sa_avg = r.avg;
                if (r.avg > best_avg + 1e-6) { best_avg = r.avg; best_r = r; best_cur = cur; }
            } else {
                cur[o1] = old1; cur[o2] = old2;
            }
        }
        cur = best_cur;

        // Final polish coordinate sweeps
        for (int sw = 0; sw < 3; ++sw) {
            int imp = 0;
            for (size_t oi = 0; oi < orbits.size(); ++oi) {
                OrbitState orig = cur[oi], bos = orig;
                for (int st = 0; st < NUM_OSTATES; ++st) {
                    OrbitState cand = (OrbitState)st;
                    if (cand == orig) continue;
                    cur[oi] = cand;
                    auto r = pool.eval(build_from_orbits(orbits, cur, prio, xy_to_orb2d), train_sg);
                    if (r.valid && r.avg > best_avg + 1e-6) {
                        best_avg = r.avg; bos = cand; best_r = r; best_cur = cur; imp++;
                    }
                }
                cur[oi] = bos;
            }
            if (imp == 0) break;
        }

        // Optimize column repair priority!
        int p_imp = 0;
        for (int p_it = 0; p_it < 400; ++p_it) {
            int c1 = rng() % n_orb2d;
            int old_p = prio[c1];
            prio[c1] = 1 + (rng() % 200);
            auto r = pool.eval(build_from_orbits(orbits, cur, prio, xy_to_orb2d), train_sg);
            if (r.valid && r.avg > best_avg + 1e-6) { best_avg = r.avg; best_r = r; p_imp++; }
            else prio[c1] = old_p;
        }

        auto cand_b = build_from_orbits(orbits, cur, prio, xy_to_orb2d);
        auto vr = pool.eval(cand_b, val_sg);
        double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::cout << "  SEED " << sidx << " DONE in " << std::setprecision(1) << dt << "s | VAL(2500)="
                  << std::setprecision(3) << vr.avg << " cost=" << vr.cost << " blocks=" << cand_b.size()
                  << " (b=" << vr.b_die << " r=" << vr.r_die << " end$=" << vr.coins_end
                  << " brn=" << vr.burned << " p_imp=" << p_imp << ")\n";
        save_json("seed3_" + std::to_string(sidx) + ".json", cand_b);
        if (vr.valid && vr.avg > global_best_val) {
            global_best_val = vr.avg;
            global_best_blocks = cand_b;
        }
    }

    // Compare against existing fort.json on the exact same 2500 validation sieges before overwriting!
    std::cout << "\nCHAMPION VAL(2500): " << global_best_val << "\n";
    save_json("best_opt3.json", global_best_blocks);
    return 0;
}
