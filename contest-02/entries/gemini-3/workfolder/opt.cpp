#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// Include the core simulation structures by refactoring or copying cleanly
static constexpr int GX = 24, GY = 24, GZ = 10;
static constexpr int NCELLS = GX * GY * GZ;
static constexpr uint16_t CORE_CELL = 6000;

inline int cell_idx(int x, int y, int z) { return (z * GY + y) * GX + x; }
inline void idx_coords(int idx, int &x, int &y, int &z) {
    x = idx % GX;
    y = (idx / GX) % GY;
    z = idx / (GX * GY);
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

struct BlockSpec {
    int x, y, z;
    int idx;
    BlockType type;
};

enum ShotKind : uint8_t { BOULDER = 0, FIREPOT = 1, RAM = 2 };
struct PreShot {
    ShotKind kind;
    int dmg;
    uint32_t offset;
    uint16_t len;
};
struct PreWave { std::vector<PreShot> shots; };
struct PreSiege {
    PreWave waves[40];
    std::vector<uint16_t> path_pool;
};

static void sample_edge(std::mt19937_64 &rng, double &x0, double &y0) {
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> pos_dist(0.5, 23.5);
    int e = edge_dist(rng);
    double p = pos_dist(rng);
    if (e == 0) { x0 = 0.0; y0 = p; }
    else if (e == 1) { x0 = 24.0; y0 = p; }
    else if (e == 2) { x0 = p; y0 = 0.0; }
    else { x0 = p; y0 = 24.0; }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double h_mid,
                           std::vector<uint16_t> &out_cells) {
    out_cells.clear();
    double vx = xt - x0, vy = yt - y0;
    double a = 3.0 - 4.0 * h_mid, b = 4.0 * h_mid - 2.5, c = 0.5;
    double t_end = (-b - std::sqrt(std::max(0.0, b * b - 4.0 * a * c))) / (2.0 * a);
    std::vector<double> ts;
    ts.reserve(80);
    ts.push_back(0.0);
    ts.push_back(t_end);
    if (std::abs(vx) > 1e-12)
        for (int k = 0; k <= 24; ++k) { double t = (k - x0) / vx; if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t); }
    if (std::abs(vy) > 1e-12)
        for (int k = 0; k <= 24; ++k) { double t = (k - y0) / vy; if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t); }
    for (int k = 1; k <= 10; ++k) {
        double d = b * b - 4.0 * a * (c - k);
        if (d > 0.0) {
            double sd = std::sqrt(d);
            double t1 = (-b + sd) / (2.0 * a), t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts.push_back(t1);
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts.push_back(t2);
        }
    }
    std::sort(ts.begin(), ts.end());
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + vx * tm);
        int iy = (int)std::floor(y0 + vy * tm);
        int iz = (int)std::floor((a * tm + b) * tm + c);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) { if (tm > 1e-6) break; continue; }
        if (iz < 0 || iz >= GZ) continue;
        if (is_core(ix, iy, iz)) { out_cells.push_back(CORE_CELL); break; }
        uint16_t cid = (uint16_t)cell_idx(ix, iy, iz);
        if (out_cells.empty() || out_cells.back() != cid) out_cells.push_back(cid);
    }
}

static void trace_ram(double x0, double y0, double xt, double yt, std::vector<uint16_t> &out_cells) {
    out_cells.clear();
    double vx = xt - x0, vy = yt - y0;
    std::vector<double> ts = {0.0, 1.0};
    if (std::abs(vx) > 1e-12)
        for (int k = 0; k <= 24; ++k) { double t = (k - x0) / vx; if (t > 1e-12 && t < 1.0 - 1e-12) ts.push_back(t); }
    if (std::abs(vy) > 1e-12)
        for (int k = 0; k <= 24; ++k) { double t = (k - y0) / vy; if (t > 1e-12 && t < 1.0 - 1e-12) ts.push_back(t); }
    std::sort(ts.begin(), ts.end());
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + vx * tm), iy = (int)std::floor(y0 + vy * tm);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) continue;
        if (is_core(ix, iy, 0)) { out_cells.push_back(CORE_CELL); break; }
        uint16_t cid = (uint16_t)cell_idx(ix, iy, 0);
        if (out_cells.empty() || out_cells.back() != cid) out_cells.push_back(cid);
    }
}

static PreSiege generate_siege(uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> h_dist(3.0, 9.0);
    std::normal_distribution<double> err_boulder(0.0, 1.6), err_fire(0.0, 2.4);
    std::uniform_real_distribution<double> ram_tgt(11.1, 12.9);
    PreSiege siege;
    siege.path_pool.reserve(40000);
    std::vector<uint16_t> tmp;
    for (int w = 1; w <= 40; ++w) {
        auto &pw = siege.waves[w - 1];
        int nb = 4 + w, nf = (w % 2 == 0) ? w : 0, nr = (w % 3 == 0) ? 2 : 0;
        std::vector<ShotKind> kinds;
        for (int i = 0; i < nb; ++i) kinds.push_back(BOULDER);
        for (int i = 0; i < nf; ++i) kinds.push_back(FIREPOT);
        std::shuffle(kinds.begin(), kinds.end(), rng);
        for (ShotKind k : kinds) {
            double x0, y0; sample_edge(rng, x0, y0);
            double h_mid = h_dist(rng);
            double xt = 12.0 + (k == BOULDER ? err_boulder(rng) : err_fire(rng));
            double yt = 12.0 + (k == BOULDER ? err_boulder(rng) : err_fire(rng));
            trace_parabola(x0, y0, xt, yt, h_mid, tmp);
            pw.shots.push_back({k, (k == BOULDER) ? (60 + 6 * w) : 0, (uint32_t)siege.path_pool.size(), (uint16_t)tmp.size()});
            siege.path_pool.insert(siege.path_pool.end(), tmp.begin(), tmp.end());
        }
        for (int i = 0; i < nr; ++i) {
            double x0, y0; sample_edge(rng, x0, y0);
            trace_ram(x0, y0, ram_tgt(rng), ram_tgt(rng), tmp);
            pw.shots.push_back({RAM, 200 + 20 * w, (uint32_t)siege.path_pool.size(), (uint16_t)tmp.size()});
            siege.path_pool.insert(siege.path_pool.end(), tmp.begin(), tmp.end());
        }
    }
    return siege;
}

struct CellNeighbors {
    int up, down, side[4], fire_nb[6];
    bool is_support_root;
} NB[NCELLS];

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
    std::vector<int> active_cells;

    void enforce_support() {
        static int q0[NCELLS], q1[NCELLS], q2[NCELLS];
        int n0 = 0, n1 = 0, n2 = 0;
        for (int id : active_cells) {
            if (btype[id] != NONE) {
                if (NB[id].is_support_root) { dist[id] = 0; q0[n0++] = id; }
                else dist[id] = 99;
            }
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
        for (int id : active_cells)
            if (btype[id] != NONE && dist[id] > 2) { btype[id] = NONE; hp[id] = 0; }
    }
};

struct EvalRes {
    bool valid = false;
    int cost = 0;
    double avg = 0, b_die = 0, r_die = 0, coins_end = 0, burned = 0;
};

static EvalRes eval_design(const std::vector<BlockSpec> &blocks, const std::vector<PreSiege> &sieges) {
    EvalRes res;
    SimState st{};
    std::vector<uint8_t> seen(NCELLS, 0);
    for (int i = 0; i < NCELLS; ++i) st.btype[i] = NONE;
    for (const auto &b : blocks) {
        if (b.x < 0 || b.x >= GX || b.y < 0 || b.y >= GY || b.z < 0 || b.z >= GZ) return res;
        if (is_core(b.x, b.y, b.z) || is_forbidden_ground(b.x, b.y, b.z) || b.type == NONE || seen[b.idx]) return res;
        seen[b.idx] = 1;
        res.cost += BLOCK_COST[b.type];
        st.btype[b.idx] = b.type;
        st.hp[b.idx] = BLOCK_HP[b.type];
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
        int coins = 1000 - res.cost, core_hp = 100, surv = 0;
        bool dead = false;
        for (int w = 0; w < 40 && !dead; ++w) {
            for (const auto &ps : sg.waves[w].shots) {
                const uint16_t *path = sg.path_pool.data() + ps.offset;
                if (ps.kind == FIREPOT) {
                    for (int i = 0; i < ps.len; ++i) {
                        uint16_t cid = path[i];
                        if (cid == CORE_CELL) break;
                        if (st.btype[cid] != NONE) {
                            if (st.btype[cid] == WOOD) {
                                int q[8], cnt = 0;
                                q[cnt++] = cid; st.btype[cid] = NONE; st.hp[cid] = 0;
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
                                brn += cnt;
                                st.enforce_support();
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
                            st.btype[b.idx] = b.type;
                            st.hp[b.idx] = BLOCK_HP[b.type];
                        }
                    }
                }
            }
        }
        sum_w += surv; cl += coins;
    }
    double n = (double)sieges.size();
    res.avg = sum_w / n; res.b_die = bd / n; res.r_die = rd / n;
    res.coins_end = cl / n; res.burned = brn / n;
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

// Builder helper: sorts blocks bottom-up (z ascending) and by priority so repair always builds bottom-up!
struct Builder {
    BlockType grid[NCELLS];
    int prio[NCELLS];
    Builder() {
        for (int i = 0; i < NCELLS; ++i) { grid[i] = NONE; prio[i] = 100; }
    }
    void set(int x, int y, int z, BlockType t, int p = 50) {
        if (x < 0 || x >= GX || y < 0 || y >= GY || z < 0 || z >= GZ) return;
        if (is_core(x, y, z) || is_forbidden_ground(x, y, z)) return;
        int id = cell_idx(x, y, z);
        grid[id] = t;
        prio[id] = p;
    }
    std::vector<BlockSpec> build() const {
        std::vector<std::tuple<int, int, int>> order; // (z_key, prio, idx)
        for (int id = 0; id < NCELLS; ++id) {
            if (grid[id] != NONE) {
                int x, y, z; idx_coords(id, x, y, z);
                // Critical: lower z MUST come before higher z in the same (x,y) column so bottom-up repair works in 1 pass!
                // If we sort by (prio_group_that_respects_z, z), wait: if column A has higher priority than column B,
                // sorting by (column_prio, z) STILL ensures (x,y,z-1) comes BEFORE (x,y,z)!!
                order.emplace_back(prio[id], z, id);
            }
        }
        std::sort(order.begin(), order.end());
        std::vector<BlockSpec> out;
        out.reserve(order.size());
        for (auto [p, z, id] : order) {
            int x, y, zz; idx_coords(id, x, y, zz);
            out.push_back({x, y, zz, id, grid[id]});
        }
        return out;
    }
};

int main() {
    init_neighbors();
    std::vector<PreSiege> sieges;
    for (int i = 0; i < 300; ++i) sieges.push_back(generate_siege(777000 + i));

    auto report = [&](const std::string &name, const std::vector<BlockSpec> &b) {
        auto r = eval_design(b, sieges);
        std::cout << std::left << std::setw(38) << name << " | "
                  << (r.valid ? "OK" : "BAD") << " | cost=" << std::setw(4) << r.cost
                  << " | avg=" << std::fixed << std::setprecision(2) << std::setw(5) << r.avg
                  << " | b_d=" << std::setprecision(2) << r.b_die
                  << " r_d=" << r.r_die
                  << " | end$=" << std::setprecision(1) << std::setw(5) << r.coins_end
                  << " | brn=" << r.burned << "\n";
        return r;
    };

    // Architecture Family A: Tight Core Dome (Artificial Floor at z=1 around core!) + Ram circles
    for (int base_mat_mode = 0; base_mat_mode < 4; ++base_mat_mode) {
        for (int h_dome : {4, 5, 6}) {
            for (int ram_rings : {5, 7, 8}) {
                Builder B;
                // 1) Support pillars at r=3 (x=8,15 or y=8,15) for middle 4 (10..13) or 6 (9..14) at z=0..1
                for (int i = 9; i <= 14; ++i) {
                    for (int z = 0; z <= 1; ++z) {
                        BlockType pt = (base_mat_mode == 0) ? IRON : STONE;
                        if (z == 0) pt = STONE;
                        B.set(8, i, z, pt, 10);
                        B.set(15, i, z, pt, 10);
                        B.set(i, 8, z, pt, 10);
                        B.set(i, 15, z, pt, 10);
                    }
                }
                // 2) Artificial floor at z=1 in 9..14 x 9..14 (or 10..13 x 10..13 + bridges at 9,14)
                for (int x = 9; x <= 14; ++x) {
                    for (int y = 9; y <= 14; ++y) {
                        if (is_core(x, y, 1)) continue;
                        bool in_inner = (x >= 10 && x <= 13 && y >= 10 && y <= 13);
                        bool is_bridge = (x >= 10 && x <= 13) || (y >= 10 && y <= 13);
                        if (!is_bridge) continue; // skip outer corners (9,9) etc to save cost!
                        BlockType ft = (base_mat_mode == 0 && in_inner) ? IRON :
                                       (base_mat_mode == 1 ? IRON : STONE);
                        B.set(x, y, 1, ft, 5);
                    }
                }
                // 3) Dome above 10..13 x 10..13 (z=2..h_dome), core top 11..12 x 11..12 up to h_dome+1
                for (int x = 10; x <= 13; ++x) {
                    for (int y = 10; y <= 13; ++y) {
                        bool is_ct = (x == 11 || x == 12) && (y == 11 || y == 12);
                        bool is_corner = (x == 10 || x == 13) && (y == 10 || y == 13);
                        int zmax = is_ct ? (h_dome + 1) : (is_corner ? (h_dome - 1) : h_dome);
                        for (int z = 2; z <= zmax; ++z) {
                            BlockType dt = STONE;
                            if (base_mat_mode == 2) {
                                // 3D checkerboard wood/stone inside, stone on outer top!
                                bool outer = (z == zmax) || (!is_ct && z >= zmax - 1);
                                dt = (!outer && ((x + y + z) % 2 == 0)) ? WOOD : STONE;
                            } else if (base_mat_mode == 3) {
                                // All 3D checkerboard wood/stone!
                                dt = ((x + y + z) % 2 == 0) ? WOOD : STONE;
                            }
                            B.set(x, y, z, dt, is_ct ? 1 : 15);
                        }
                    }
                }
                // 4) Euclidean circular ram rings at z=0 in Goldilocks radius R in [5.5 .. 10.8]
                for (int x = 1; x <= 22; ++x) {
                    for (int y = 1; y <= 22; ++y) {
                        if (is_forbidden_ground(x, y, 0)) continue;
                        double dist = std::hypot(x - 11.5, y - 11.5);
                        // Outer radius 10.6 down to 10.6 - ram_rings * 0.75
                        if (dist <= 10.6 && dist >= 10.6 - ram_rings * 0.72) {
                            // Checkerboard or concentric rings? Wait: at R>=6.5 firepots almost never hit!
                            // Still, let's check pure wood vs stone inner
                            BlockType rt = (dist < 6.0) ? STONE : WOOD;
                            if (B.grid[cell_idx(x, y, 0)] == NONE)
                                B.set(x, y, 0, rt, 30);
                        }
                    }
                }
                std::ostringstream nm;
                nm << "Dome_m" << base_mat_mode << "_h" << h_dome << "_rr" << ram_rings;
                report(nm.str(), B.build());
            }
        }
    }

    // Architecture Family B: 100% Repairable Tall Ring at r=3 (and optional r=4) + Core-Top Mushroom!
    for (int mode = 0; mode < 4; ++mode) {
        for (int h3 : {5, 6, 7}) {
            Builder B;
            // Core tower + 1-2 step mushroom cap at z=2..h3
            for (int x = 10; x <= 13; ++x) {
                for (int y = 10; y <= 13; ++y) {
                    bool ct = (x == 11 || x == 12) && (y == 11 || y == 12);
                    if (!ct && mode == 0) continue; // mode 0: ONLY 100% repairable blocks!
                    int zm = ct ? (h3 + 1) : 4;
                    for (int z = 2; z <= zm; ++z) {
                        BlockType t = (ct && z < zm && ((x + y + z) % 2 == 0)) ? WOOD : STONE;
                        if (!ct && z == 2) t = IRON;
                        B.set(x, y, z, t, ct ? 1 : 20);
                    }
                }
            }
            // r=3 wall (8..15 border), z=0..h3
            for (int x = 8; x <= 15; ++x) {
                for (int y = 8; y <= 15; ++y) {
                    if (x == 8 || x == 15 || y == 8 || y == 15) {
                        bool corner = (x == 8 || x == 15) && (y == 8 || y == 15);
                        int zm = corner ? (h3 - 1) : h3;
                        for (int z = 0; z <= zm; ++z) {
                            BlockType t = STONE;
                            if (mode >= 2 && z < zm && ((x + y + z) % 2 == 0)) t = WOOD;
                            B.set(x, y, z, t, 10);
                        }
                    }
                }
            }
            // Optional r=4 wall (7..16 border) in mode 1 & 3 so wall is 2 blocks thick!
            if (mode == 1 || mode == 3) {
                for (int x = 7; x <= 16; ++x) {
                    for (int y = 7; y <= 16; ++y) {
                        if (x == 7 || x == 16 || y == 7 || y == 16) {
                            if ((x == 7 || x == 16) && (y == 7 || y == 16)) continue;
                            for (int z = 0; z <= h3 - 1; ++z) {
                                B.set(x, y, z, STONE, 15);
                            }
                        }
                    }
                }
            }
            // Circular wood ram rings at z=0
            for (int x = 1; x <= 22; ++x) {
                for (int y = 1; y <= 22; ++y) {
                    if (is_forbidden_ground(x, y, 0)) continue;
                    double dist = std::hypot(x - 11.5, y - 11.5);
                    if (dist <= 10.7 && dist >= 6.2 && B.grid[cell_idx(x, y, 0)] == NONE) {
                        B.set(x, y, 0, WOOD, 30);
                    }
                }
            }
            std::ostringstream nm;
            nm << "RepWall_m" << mode << "_h" << h3;
            report(nm.str(), B.build());
        }
    }
    return 0;
}
