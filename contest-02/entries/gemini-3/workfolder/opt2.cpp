#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

// Reuse simulation engine from opt.cpp via clean single file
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
    uint8_t btype[NCELLS]; int16_t hp[NCELLS]; uint8_t dist[NCELLS];
    std::vector<int> active_cells;
    void enforce_support() {
        static int q0[NCELLS], q1[NCELLS], q2[NCELLS];
        int n0 = 0, n1 = 0, n2 = 0;
        for (int id : active_cells) if (btype[id] != NONE) {
            if (NB[id].is_support_root) { dist[id] = 0; q0[n0++] = id; } else dist[id] = 99;
        }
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
        for (int id : active_cells) if (btype[id] != NONE && dist[id] > 2) { btype[id] = NONE; hp[id] = 0; }
    }
};

struct EvalRes { bool valid = false; int cost = 0; double avg = 0, b_die = 0, r_die = 0, coins_end = 0, burned = 0; };
static EvalRes eval_design(const std::vector<BlockSpec> &blocks, const std::vector<PreSiege> &sieges) {
    EvalRes res; SimState st{};
    uint8_t seen[NCELLS] = {0};
    for (int i = 0; i < NCELLS; ++i) st.btype[i] = NONE;
    for (const auto &b : blocks) {
        if (b.x < 0 || b.x >= GX || b.y < 0 || b.y >= GY || b.z < 0 || b.z >= GZ) return res;
        if (is_core(b.x, b.y, b.z) || is_forbidden_ground(b.x, b.y, b.z) || b.type == NONE || seen[b.idx]) return res;
        seen[b.idx] = 1; res.cost += BLOCK_COST[b.type];
        st.btype[b.idx] = b.type; st.hp[b.idx] = BLOCK_HP[b.type];
        st.active_cells.push_back(b.idx);
    }
    if (res.cost > 1000) return res;
    st.enforce_support();
    for (const auto &b : blocks) if (st.btype[b.idx] == NONE) return res;
    res.valid = true;

    double sum_w = 0; int bd = 0, rd = 0; long long cl = 0, brn = 0;
    for (const auto &sg : sieges) {
        for (int id : st.active_cells) { st.btype[id] = NONE; st.hp[id] = 0; }
        for (const auto &b : blocks) { st.btype[b.idx] = b.type; st.hp[b.idx] = BLOCK_HP[b.type]; }
        int coins = 1000 - res.cost, core_hp = 100, surv = 0; bool dead = false;
        for (int w = 0; w < 40 && !dead; ++w) {
            for (const auto &ps : sg.waves[w].shots) {
                const uint16_t *path = sg.path_pool.data() + ps.offset;
                if (ps.kind == FIREPOT) {
                    for (int i = 0; i < ps.len; ++i) {
                        uint16_t cid = path[i]; if (cid == CORE_CELL) break;
                        if (st.btype[cid] != NONE) {
                            if (st.btype[cid] == WOOD) {
                                int q[8], cnt = 0; q[cnt++] = cid; st.btype[cid] = NONE; st.hp[cid] = 0;
                                for (int qi = 0; qi < cnt && cnt < 8; ++qi) {
                                    int u = q[qi];
                                    for (int d = 0; d < 6; ++d) {
                                        int v = NB[u].fire_nb[d];
                                        if (v != -1 && st.btype[v] == WOOD) {
                                            st.btype[v] = NONE; st.hp[v] = 0; q[cnt++] = v;
                                            if (cnt == 8) break;
                                        }
                                    }
                                }
                                brn += cnt; st.enforce_support();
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
                            if (core_hp <= 0) { dead = true; if (ps.kind == BOULDER) bd++; else rd++; }
                            break;
                        }
                        if (st.btype[cid] != NONE) {
                            if (st.hp[cid] > dmg) { st.hp[cid] -= (int16_t)dmg; dmg = 0; break; }
                            else { dmg -= st.hp[cid]; st.btype[cid] = NONE; st.hp[cid] = 0; st.enforce_support(); }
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
        sum_w += surv; cl += coins;
    }
    double n = (double)sieges.size();
    res.avg = sum_w / n; res.b_die = bd / n; res.r_die = rd / n; res.coins_end = cl / n; res.burned = brn / n;
    return res;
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

// Build D4 symmetry orbits!
// Canonical rep of (x,y) is (min(x,23-x), min(y,23-y)) sorted so rx <= ry (rx in 0..11, ry in rx..11).
struct Orbit {
    int rx, ry, z;
    std::vector<int> cells; // 4 or 8 cell indices
};

enum OrbitState : uint8_t { O_NONE = 0, O_WOOD = 1, O_CHECKER = 2, O_STONE = 3, O_IRON = 4 };

static std::vector<BlockSpec> build_from_orbits(const std::vector<Orbit> &orbits,
                                                const std::vector<OrbitState> &state,
                                                const std::vector<int> &col_prio) {
    BlockType grid[NCELLS];
    for (int i = 0; i < NCELLS; ++i) grid[i] = NONE;
    for (size_t oi = 0; oi < orbits.size(); ++oi) {
        OrbitState os = state[oi];
        if (os == O_NONE) continue;
        for (int cid : orbits[oi].cells) {
            int x, y, z; idx_coords(cid, x, y, z);
            if (is_core(x, y, z) || is_forbidden_ground(x, y, z)) continue;
            if (os == O_WOOD) grid[cid] = WOOD;
            else if (os == O_STONE) grid[cid] = STONE;
            else if (os == O_IRON) grid[cid] = IRON;
            else if (os == O_CHECKER) grid[cid] = ((x + y + z) % 2 == 0) ? WOOD : STONE;
        }
    }
    // Repair order: strictly bottom-up in z, or column-priority then z!
    // Wait: sorting by (z_is_not_root_first? NO! z=0 and core_top FIRST, or simply (col_prio, z))!
    // Since col_prio depends ONLY on (x,y), for any fixed (x,y), (col_prio(x,y), z-1) ALWAYS precedes (col_prio(x,y), z)!!
    // That guarantees 100% single-pass bottom-up repair of EVERY repairable column while repairing most critical columns first when coins run low!
    std::vector<std::tuple<int, int, int>> ord;
    for (int cid = 0; cid < NCELLS; ++cid) {
        if (grid[cid] != NONE) {
            int x, y, z; idx_coords(cid, x, y, z);
            int xy = y * GX + x;
            ord.emplace_back(col_prio[xy], z, cid);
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
    // Build all valid orbits (excluding core & forbidden ground, and skipping outer edge r=11 at z>=1 etc. Wait: keep ALL valid orbits!)
    int orb_id[12][12][10];
    for (int i = 0; i < 12; ++i) for (int j = 0; j < 12; ++j) for (int z = 0; z < 10; ++z) orb_id[i][j][z] = -1;
    std::vector<Orbit> orbits;
    for (int z = 0; z < GZ; ++z) {
        for (int rx = 0; rx < 12; ++rx) {
            for (int ry = rx; ry < 12; ++ry) {
                // Check if valid cell
                // Note: rx, ry in 0..11 corresponds to x=rx, y=ry
                if (is_core(rx, ry, z) || is_forbidden_ground(rx, ry, z)) continue;
                // Pruning: above z>=1, we never need blocks far from core (dist > 6.5 from 11.5 -> rx < 5 and ry < 5? Wait: rx<=ry, dist from 11.5 is hypot(11.5-rx, 11.5-ry). Since rx<=ry, 11.5-rx >= 11.5-ry!)
                double dist = std::hypot(11.5 - rx, 11.5 - ry);
                if (z >= 1 && dist > 6.2) continue;
                if (z == 0 && dist > 11.2) continue; // skip outer corners at z=0 too!
                Orbit ob{rx, ry, z, {}};
                for (int x = 0; x < GX; ++x) {
                    for (int y = 0; y < GY; ++y) {
                        int cx = std::min(x, 23 - x), cy = std::min(y, 23 - y);
                        if (cx > cy) std::swap(cx, cy);
                        if (cx == rx && cy == ry) ob.cells.push_back(cell_idx(x, y, z));
                    }
                }
                orb_id[rx][ry][z] = (int)orbits.size();
                orbits.push_back(ob);
            }
        }
    }
    std::cout << "Active D4 orbits: " << orbits.size() << "\n";

    std::vector<int> col_prio(GX * GY, 50);
    for (int y = 0; y < GY; ++y) {
        for (int x = 0; x < GX; ++x) {
            double d = std::hypot(x - 11.5, y - 11.5);
            // Core top highest prio (1), then inner boulder ring, then ram shield
            if ((x == 11 || x == 12) && (y == 11 || y == 12)) col_prio[y * GX + x] = 1;
            else col_prio[y * GX + x] = 10 + (int)(d * 10.0);
        }
    }

    // Training set: 250 sieges for fast search, validation set: 1000 sieges!
    std::vector<PreSiege> train_sg, val_sg;
    for (int i = 0; i < 250; ++i) train_sg.push_back(generate_siege(100000 + i));
    for (int i = 0; i < 1000; ++i) val_sg.push_back(generate_siege(500000 + i));

    // Seed smart starting candidate: core tower + inner r=3 stone/checker wall + z=0 compact stone/wood ram rings (cost ~450!)
    std::vector<OrbitState> cur(orbits.size(), O_NONE);
    for (size_t i = 0; i < orbits.size(); ++i) {
        int rx = orbits[i].rx, ry = orbits[i].ry, z = orbits[i].z;
        double d = std::hypot(11.5 - rx, 11.5 - ry);
        int cheb = std::max(11 - rx, 11 - ry); // 0=core(11,11), 1=10..13, 2=9..14, 3=8..15
        if (cheb == 0 && z >= 2 && z <= 6) cur[i] = (z == 6) ? O_STONE : O_CHECKER;
        if (cheb == 3 && z >= 0 && z <= 5 && d <= 4.6) cur[i] = (z == 5 || z == 0) ? O_STONE : O_CHECKER;
        if (z == 0 && d >= 3.5 && d <= 6.2) cur[i] = O_STONE;
        if (z == 0 && d > 6.2 && d <= 9.2) cur[i] = O_WOOD;
    }

    auto cur_blocks = build_from_orbits(orbits, cur, col_prio);
    auto best_res = eval_design(cur_blocks, train_sg);
    auto best_state = cur;
    std::cout << "Initial seed: valid=" << best_res.valid << " cost=" << best_res.cost
              << " avg=" << best_res.avg << " (b=" << best_res.b_die << " r=" << best_res.r_die
              << " end$=" << best_res.coins_end << ")\n";

    // Coordinate ascent + Simulated Annealing over D4 orbits!
    std::mt19937_64 rng(12345);
    double cur_avg = best_res.valid ? best_res.avg : -1.0;

    // Pass 1: Randomized coordinate ascent sweeps (try all 5 states on each orbit!)
    for (int sweep = 0; sweep < 6; ++sweep) {
        std::vector<size_t> order(orbits.size());
        for (size_t i = 0; i < orbits.size(); ++i) order[i] = i;
        std::shuffle(order.begin(), order.end(), rng);
        int improved = 0;
        for (size_t oi : order) {
            OrbitState orig = cur[oi];
            OrbitState best_os = orig;
            for (int s = 0; s < 5; ++s) {
                OrbitState cand = (OrbitState)s;
                if (cand == orig) continue;
                cur[oi] = cand;
                auto b = build_from_orbits(orbits, cur, col_prio);
                auto r = eval_design(b, train_sg);
                if (r.valid && r.avg > cur_avg + 1e-6) {
                    cur_avg = r.avg;
                    best_os = cand;
                    best_res = r;
                    best_state = cur;
                    improved++;
                }
            }
            cur[oi] = best_os;
        }
        std::cout << "Sweep " << sweep << ": improvements=" << improved
                  << " cost=" << best_res.cost << " train_avg=" << std::fixed << std::setprecision(3) << cur_avg
                  << " (b=" << best_res.b_die << " r=" << best_res.r_die << " end$=" << best_res.coins_end
                  << " brn=" << best_res.burned << ")\n";
        if (improved == 0) break;
    }

    // Pass 2: Two-orbit coupled moves (e.g. adding a support orbit + supported orbit together, or swapping budget between two orbits!)
    std::uniform_int_distribution<size_t> odist(0, orbits.size() - 1);
    std::uniform_int_distribution<int> sdist(0, 4);
    int pair_imp = 0;
    for (int it = 0; it < 1500; ++it) {
        size_t o1 = odist(rng), o2 = odist(rng);
        if (o1 == o2) continue;
        OrbitState s1 = (OrbitState)sdist(rng), s2 = (OrbitState)sdist(rng);
        OrbitState old1 = cur[o1], old2 = cur[o2];
        if (s1 == old1 && s2 == old2) continue;
        cur[o1] = s1; cur[o2] = s2;
        auto b = build_from_orbits(orbits, cur, col_prio);
        auto r = eval_design(b, train_sg);
        if (r.valid && r.avg > cur_avg + 1e-6) {
            cur_avg = r.avg;
            best_res = r;
            best_state = cur;
            pair_imp++;
        } else {
            cur[o1] = old1; cur[o2] = old2;
        }
    }
    std::cout << "Pair search improvements=" << pair_imp << " train_avg=" << cur_avg << " cost=" << best_res.cost << "\n";

    // Pass 3: One more coordinate sweep to polish!
    for (int sweep = 0; sweep < 2; ++sweep) {
        int improved = 0;
        for (size_t oi = 0; oi < orbits.size(); ++oi) {
            OrbitState orig = cur[oi], best_os = orig;
            for (int s = 0; s < 5; ++s) {
                OrbitState cand = (OrbitState)s;
                if (cand == orig) continue;
                cur[oi] = cand;
                auto b = build_from_orbits(orbits, cur, col_prio);
                auto r = eval_design(b, train_sg);
                if (r.valid && r.avg > cur_avg + 1e-6) {
                    cur_avg = r.avg; best_os = cand; best_res = r; best_state = cur; improved++;
                }
            }
            cur[oi] = best_os;
        }
        std::cout << "Polish sweep " << sweep << ": imp=" << improved << " train_avg=" << cur_avg << "\n";
        if (improved == 0) break;
    }

    auto final_blocks = build_from_orbits(orbits, best_state, col_prio);
    auto val_res = eval_design(final_blocks, val_sg);
    std::cout << "\nVALIDATION (1000 sieges): valid=" << val_res.valid
              << " blocks=" << final_blocks.size()
              << " cost=" << val_res.cost << " (repair=" << (1000 - val_res.cost) << ")"
              << " avg_waves=" << std::fixed << std::setprecision(3) << val_res.avg
              << " b_die=" << val_res.b_die << " r_die=" << val_res.r_die
              << " coins_end=" << val_res.coins_end << " burned=" << val_res.burned << "\n";
    save_json("cand1.json", final_blocks);
    return 0;
}
