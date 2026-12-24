#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <queue>
#include <random>
#include <regex>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

static constexpr int GX = 24, GY = 24, GZ = 10;
static constexpr int NCELLS = GX * GY * GZ; // 5760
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
    bool hits_core_if_unblocked;
};

struct PreWave {
    std::vector<PreShot> shots;
};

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
                           std::vector<uint16_t> &out_cells, bool &hits_core) {
    out_cells.clear();
    hits_core = false;
    double vx = xt - x0;
    double vy = yt - y0;
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    // End when z(t) == 0 for t > 0: a*t^2 + b*t + c = 0
    double disc0 = b * b - 4.0 * a * c;
    double t_end = (-b - std::sqrt(std::max(0.0, disc0))) / (2.0 * a); // a < 0, positive root

    std::vector<double> ts;
    ts.reserve(80);
    ts.push_back(0.0);
    ts.push_back(t_end);

    if (std::abs(vx) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - x0) / vx;
            if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t);
        }
    }
    if (std::abs(vy) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - y0) / vy;
            if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t);
        }
    }
    for (int k = 1; k <= 10; ++k) {
        double cc = c - k;
        double d = b * b - 4.0 * a * cc;
        if (d > 0.0) {
            double sd = std::sqrt(d);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts.push_back(t1);
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts.push_back(t2);
        }
    }
    std::sort(ts.begin(), ts.end());

    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + vx * tm;
        double ym = y0 + vy * tm;
        double zm = (a * tm + b) * tm + c;
        int ix = (int)std::floor(xm);
        int iy = (int)std::floor(ym);
        int iz = (int)std::floor(zm);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) {
            // Once horizontal ray leaves [0,24]^2 after entering, it never comes back (linear x,y)
            if (tm > 1e-6) break;
            continue;
        }
        if (iz < 0 || iz >= GZ) continue;
        if (is_core(ix, iy, iz)) {
            out_cells.push_back(CORE_CELL);
            hits_core = true;
            break;
        }
        uint16_t cid = (uint16_t)cell_idx(ix, iy, iz);
        if (out_cells.empty() || out_cells.back() != cid) {
            out_cells.push_back(cid);
        }
    }
}

static void trace_ram(double x0, double y0, double xt, double yt,
                      std::vector<uint16_t> &out_cells, bool &hits_core) {
    out_cells.clear();
    hits_core = false;
    double vx = xt - x0;
    double vy = yt - y0;
    double t_end = 1.0;
    std::vector<double> ts;
    ts.reserve(56);
    ts.push_back(0.0);
    ts.push_back(t_end);
    if (std::abs(vx) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - x0) / vx;
            if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t);
        }
    }
    if (std::abs(vy) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - y0) / vy;
            if (t > 1e-12 && t < t_end - 1e-12) ts.push_back(t);
        }
    }
    std::sort(ts.begin(), ts.end());
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + vx * tm);
        int iy = (int)std::floor(y0 + vy * tm);
        if (ix < 0 || ix >= GX || iy < 0 || iy >= GY) continue;
        if (is_core(ix, iy, 0)) {
            out_cells.push_back(CORE_CELL);
            hits_core = true;
            break;
        }
        uint16_t cid = (uint16_t)cell_idx(ix, iy, 0);
        if (out_cells.empty() || out_cells.back() != cid) {
            out_cells.push_back(cid);
        }
    }
}

static PreSiege generate_siege(uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> h_dist(3.0, 9.0);
    std::normal_distribution<double> err_boulder(0.0, 1.6);
    std::normal_distribution<double> err_fire(0.0, 2.4);
    std::uniform_real_distribution<double> ram_tgt(11.1, 12.9);

    PreSiege siege;
    siege.path_pool.reserve(40000);
    std::vector<uint16_t> tmp;

    for (int w = 1; w <= 40; ++w) {
        auto &pw = siege.waves[w - 1];
        int nb = 4 + w;
        int nf = (w % 2 == 0) ? w : 0;
        int nr = (w % 3 == 0) ? 2 : 0;

        std::vector<ShotKind> kinds;
        kinds.reserve(nb + nf);
        for (int i = 0; i < nb; ++i) kinds.push_back(BOULDER);
        for (int i = 0; i < nf; ++i) kinds.push_back(FIREPOT);
        std::shuffle(kinds.begin(), kinds.end(), rng);

        pw.shots.reserve(nb + nf + nr);
        for (ShotKind k : kinds) {
            double x0, y0;
            sample_edge(rng, x0, y0);
            double h_mid = h_dist(rng);
            double xt = 12.0 + (k == BOULDER ? err_boulder(rng) : err_fire(rng));
            double yt = 12.0 + (k == BOULDER ? err_boulder(rng) : err_fire(rng));
            bool hits_core = false;
            trace_parabola(x0, y0, xt, yt, h_mid, tmp, hits_core);
            PreShot ps;
            ps.kind = k;
            ps.dmg = (k == BOULDER) ? (60 + 6 * w) : 0;
            ps.offset = (uint32_t)siege.path_pool.size();
            ps.len = (uint16_t)tmp.size();
            ps.hits_core_if_unblocked = hits_core;
            siege.path_pool.insert(siege.path_pool.end(), tmp.begin(), tmp.end());
            pw.shots.push_back(ps);
        }
        for (int i = 0; i < nr; ++i) {
            double x0, y0;
            sample_edge(rng, x0, y0);
            double xt = ram_tgt(rng);
            double yt = ram_tgt(rng);
            bool hits_core = false;
            trace_ram(x0, y0, xt, yt, tmp, hits_core);
            PreShot ps;
            ps.kind = RAM;
            ps.dmg = 200 + 20 * w;
            ps.offset = (uint32_t)siege.path_pool.size();
            ps.len = (uint16_t)tmp.size();
            ps.hits_core_if_unblocked = hits_core;
            siege.path_pool.insert(siege.path_pool.end(), tmp.begin(), tmp.end());
            pw.shots.push_back(ps);
        }
    }
    return siege;
}

// Precomputed neighbor table for speed
struct CellNeighbors {
    int up;            // -1 if none
    int down;          // -1 if none
    int side[4];       // +x, -x, +y, -y (-1 if out of bounds)
    int fire_nb[6];    // up, +x, -x, +y, -y, down (-1 if out of bounds)
    bool is_support_root;
};

static CellNeighbors NB[NCELLS];
static void init_neighbors() {
    for (int z = 0; z < GZ; ++z) {
        for (int y = 0; y < GY; ++y) {
            for (int x = 0; x < GX; ++x) {
                int id = cell_idx(x, y, z);
                NB[id].up = (z + 1 < GZ) ? cell_idx(x, y, z + 1) : -1;
                NB[id].down = (z - 1 >= 0) ? cell_idx(x, y, z - 1) : -1;
                NB[id].side[0] = (x + 1 < GX) ? cell_idx(x + 1, y, z) : -1;
                NB[id].side[1] = (x - 1 >= 0) ? cell_idx(x - 1, y, z) : -1;
                NB[id].side[2] = (y + 1 < GY) ? cell_idx(x, y + 1, z) : -1;
                NB[id].side[3] = (y - 1 >= 0) ? cell_idx(x, y - 1, z) : -1;
                NB[id].fire_nb[0] = NB[id].up;
                NB[id].fire_nb[1] = NB[id].side[0];
                NB[id].fire_nb[2] = NB[id].side[1];
                NB[id].fire_nb[3] = NB[id].side[2];
                NB[id].fire_nb[4] = NB[id].side[3];
                NB[id].fire_nb[5] = NB[id].down;
                NB[id].is_support_root = (z == 0) || is_on_core_top(x, y, z);
            }
        }
    }
}

// Check support over active cells (we pass list of active block cell indices for fast sparse check!)
struct SimState {
    uint8_t btype[NCELLS];
    int16_t hp[NCELLS];
    uint8_t dist[NCELLS];
    std::vector<int> active_cells; // superset of currently standing cells

    void enforce_support() {
        // Bucket 0-1 BFS with max dist 2! We can literally use 3 fixed vectors/arrays q0, q1, q2!
        static int q0[NCELLS], q1[NCELLS], q2[NCELLS];
        int n0 = 0, n1 = 0, n2 = 0;

        for (int id : active_cells) {
            if (btype[id] != NONE) {
                if (NB[id].is_support_root) {
                    dist[id] = 0;
                    q0[n0++] = id;
                } else {
                    dist[id] = 99;
                }
            }
        }
        // Process dist 0: propagate UP (cost 0) and SIDE (cost 1)
        for (int i = 0; i < n0; ++i) {
            int u = q0[i];
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 0) {
                dist[up] = 0;
                q0[n0++] = up;
            }
            for (int s = 0; s < 4; ++s) {
                int v = NB[u].side[s];
                if (v != -1 && btype[v] != NONE && dist[v] > 1) {
                    dist[v] = 1;
                    q1[n1++] = v;
                }
            }
        }
        // Process dist 1: propagate UP (cost 0 -> dist 1) and SIDE (cost 1 -> dist 2)
        for (int i = 0; i < n1; ++i) {
            int u = q1[i];
            if (dist[u] != 1) continue;
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 1) {
                dist[up] = 1;
                q1[n1++] = up;
            }
            for (int s = 0; s < 4; ++s) {
                int v = NB[u].side[s];
                if (v != -1 && btype[v] != NONE && dist[v] > 2) {
                    dist[v] = 2;
                    q2[n2++] = v;
                }
            }
        }
        // Process dist 2: propagate UP only (cost 0 -> dist 2)
        for (int i = 0; i < n2; ++i) {
            int u = q2[i];
            if (dist[u] != 2) continue;
            int up = NB[u].up;
            if (up != -1 && btype[up] != NONE && dist[up] > 2) {
                dist[up] = 2;
                q2[n2++] = up;
            }
        }
        // Remove unsupported blocks
        for (int id : active_cells) {
            if (btype[id] != NONE && dist[id] > 2) {
                btype[id] = NONE;
                hp[id] = 0;
            }
        }
    }
};

static bool validate_fort(const std::vector<BlockSpec> &blocks, std::string &err, int &init_cost) {
    init_cost = 0;
    std::vector<uint8_t> seen(NCELLS, 0);
    SimState st{};
    for (int i = 0; i < NCELLS; ++i) st.btype[i] = NONE;

    for (const auto &b : blocks) {
        if (b.x < 0 || b.x >= GX || b.y < 0 || b.y >= GY || b.z < 0 || b.z >= GZ) {
            err = "Block outside grid";
            return false;
        }
        if (is_core(b.x, b.y, b.z)) {
            err = "Block inside core";
            return false;
        }
        if (is_forbidden_ground(b.x, b.y, b.z)) {
            err = "Block on forbidden ground around core";
            return false;
        }
        if (b.type == NONE) {
            err = "Unknown block type";
            return false;
        }
        if (seen[b.idx]) {
            err = "Duplicate block cell";
            return false;
        }
        seen[b.idx] = 1;
        init_cost += BLOCK_COST[b.type];
        st.btype[b.idx] = b.type;
        st.hp[b.idx] = BLOCK_HP[b.type];
        st.active_cells.push_back(b.idx);
    }
    if (init_cost > 1000) {
        err = "Over budget: " + std::to_string(init_cost);
        return false;
    }
    st.enforce_support();
    for (const auto &b : blocks) {
        if (st.btype[b.idx] == NONE) {
            err = "Block without support at (" + std::to_string(b.x) + "," +
                  std::to_string(b.y) + "," + std::to_string(b.z) + ")";
            return false;
        }
    }
    return true;
}

struct EvalStats {
    double avg_waves = 0.0;
    double std_err = 0.0;
    double boulder_deaths = 0.0;
    double ram_deaths = 0.0;
    double avg_coins_left = 0.0;
    double avg_wood_burned = 0.0;
};

static EvalStats evaluate_fort(const std::vector<BlockSpec> &blocks, int init_cost,
                               const std::vector<PreSiege> &sieges) {
    EvalStats stats;
    SimState st{};
    for (int i = 0; i < NCELLS; ++i) { st.btype[i] = NONE; st.hp[i] = 0; }
    st.active_cells.reserve(blocks.size());
    for (const auto &b : blocks) st.active_cells.push_back(b.idx);

    double sum_w = 0.0, sum_w2 = 0.0;
    int b_deaths = 0, r_deaths = 0;
    long long total_coins_left = 0;
    long long total_burned = 0;

    for (const auto &siege : sieges) {
        // Reset fort
        for (int id : st.active_cells) { st.btype[id] = NONE; st.hp[id] = 0; }
        for (const auto &b : blocks) {
            st.btype[b.idx] = b.type;
            st.hp[b.idx] = BLOCK_HP[b.type];
        }
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 0;
        bool dead = false;

        for (int w = 0; w < 40 && !dead; ++w) {
            const auto &pw = siege.waves[w];
            for (const auto &ps : pw.shots) {
                const uint16_t *path = siege.path_pool.data() + ps.offset;
                int plen = ps.len;

                if (ps.kind == FIREPOT) {
                    for (int i = 0; i < plen; ++i) {
                        uint16_t cid = path[i];
                        if (cid == CORE_CELL) break;
                        if (st.btype[cid] != NONE) {
                            if (st.btype[cid] == WOOD) {
                                // BFS up to 8 wood blocks
                                int burned[8];
                                int nb_cnt = 0;
                                burned[nb_cnt++] = cid;
                                st.btype[cid] = NONE;
                                st.hp[cid] = 0;
                                for (int qi = 0; qi < nb_cnt && nb_cnt < 8; ++qi) {
                                    int u = burned[qi];
                                    for (int d = 0; d < 6; ++d) {
                                        int v = NB[u].fire_nb[d];
                                        if (v != -1 && st.btype[v] == WOOD) {
                                            st.btype[v] = NONE;
                                            st.hp[v] = 0;
                                            burned[nb_cnt++] = v;
                                            if (nb_cnt == 8) break;
                                        }
                                    }
                                }
                                total_burned += nb_cnt;
                                st.enforce_support();
                            }
                            break; // Firepot stops at first standing block regardless of type
                        }
                    }
                } else {
                    // BOULDER or RAM
                    int dmg = ps.dmg;
                    for (int i = 0; i < plen && dmg > 0; ++i) {
                        uint16_t cid = path[i];
                        if (cid == CORE_CELL) {
                            core_hp -= dmg;
                            dmg = 0;
                            if (core_hp <= 0) {
                                dead = true;
                                if (ps.kind == BOULDER) b_deaths++;
                                else r_deaths++;
                            }
                            break;
                        }
                        if (st.btype[cid] != NONE) {
                            if (st.hp[cid] > dmg) {
                                st.hp[cid] -= (int16_t)dmg;
                                dmg = 0;
                                break;
                            } else {
                                dmg -= st.hp[cid];
                                st.btype[cid] = NONE;
                                st.hp[cid] = 0;
                                // Support checked AFTER each block broken, BEFORE shot goes on!
                                st.enforce_support();
                            }
                        }
                    }
                    if (dead) break;
                }
            }
            if (!dead) {
                survived++;
                // Repair pass
                for (const auto &b : blocks) {
                    if (st.btype[b.idx] == NONE) {
                        int c = BLOCK_COST[b.type];
                        if (coins >= c) {
                            bool supported_below = NB[b.idx].is_support_root ||
                                                   (NB[b.idx].down != -1 && st.btype[NB[b.idx].down] != NONE);
                            if (supported_below) {
                                coins -= c;
                                st.btype[b.idx] = b.type;
                                st.hp[b.idx] = BLOCK_HP[b.type];
                            }
                        }
                    }
                }
            }
        }
        sum_w += survived;
        sum_w2 += (double)survived * survived;
        total_coins_left += coins;
    }

    double n = (double)sieges.size();
    stats.avg_waves = sum_w / n;
    double var = std::max(0.0, (sum_w2 / n) - stats.avg_waves * stats.avg_waves);
    stats.std_err = std::sqrt(var / n);
    stats.boulder_deaths = b_deaths / n;
    stats.ram_deaths = r_deaths / n;
    stats.avg_coins_left = total_coins_left / n;
    stats.avg_wood_burned = total_burned / n;
    return stats;
}

static bool load_fort_json(const std::string &path, std::vector<BlockSpec> &blocks, std::string &err) {
    std::ifstream f(path);
    if (!f) { err = "Cannot open " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();

    // Fast simple parser for {"x": ..., "y": ..., "z": ..., "type": "..."} objects
    blocks.clear();
    size_t pos = 0;
    // Find "blocks"
    pos = s.find("\"blocks\"");
    if (pos == std::string::npos) { err = "No 'blocks' key"; return false; }
    pos = s.find('[', pos);
    if (pos == std::string::npos) { err = "No '[' after blocks"; return false; }

    while (true) {
        size_t ob = s.find('{', pos);
        if (ob == std::string::npos) break;
        size_t cb = s.find('}', ob);
        if (cb == std::string::npos) { err = "Unclosed '{'"; return false; }
        std::string obj = s.substr(ob, cb - ob + 1);
        pos = cb + 1;

        auto get_int = [&](const char *key, int &out) -> bool {
            size_t kp = obj.find(key);
            if (kp == std::string::npos) return false;
            kp = obj.find(':', kp);
            if (kp == std::string::npos) return false;
            out = std::stoi(obj.substr(kp + 1));
            return true;
        };
        int x = 0, y = 0, z = 0;
        if (!get_int("\"x\"", x) || !get_int("\"y\"", y) || !get_int("\"z\"", z)) {
            err = "Missing x/y/z in " + obj;
            return false;
        }
        BlockType bt = NONE;
        if (obj.find("\"wood\"") != std::string::npos) bt = WOOD;
        else if (obj.find("\"stone\"") != std::string::npos) bt = STONE;
        else if (obj.find("\"iron\"") != std::string::npos) bt = IRON;

        BlockSpec bs{x, y, z, (x >= 0 && x < GX && y >= 0 && y < GY && z >= 0 && z < GZ) ? cell_idx(x, y, z) : 0, bt};
        blocks.push_back(bs);
    }
    return true;
}

static void run_analysis(int nsieges) {
    std::vector<long long> core_b(NCELLS, 0), miss_b(NCELLS, 0);
    std::vector<long long> core_f(NCELLS, 0), all_f(NCELLS, 0);
    std::vector<long long> ram_hits(NCELLS, 0);
    long long total_b = 0, total_core_b = 0;

    for (int s = 0; s < nsieges; ++s) {
        PreSiege sg = generate_siege(10000 + s);
        for (int w = 0; w < 25; ++w) { // focus on waves 1..25 where forts live/die
            for (const auto &ps : sg.waves[w].shots) {
                const uint16_t *path = sg.path_pool.data() + ps.offset;
                if (ps.kind == BOULDER) {
                    total_b++;
                    if (ps.hits_core_if_unblocked) total_core_b++;
                    for (int i = 0; i < ps.len; ++i) {
                        if (path[i] == CORE_CELL) break;
                        if (ps.hits_core_if_unblocked) core_b[path[i]]++;
                        else miss_b[path[i]]++;
                    }
                } else if (ps.kind == FIREPOT) {
                    for (int i = 0; i < ps.len; ++i) {
                        if (path[i] == CORE_CELL) break;
                        all_f[path[i]]++;
                        if (ps.hits_core_if_unblocked) core_f[path[i]]++;
                    }
                } else {
                    for (int i = 0; i < ps.len; ++i) {
                        if (path[i] == CORE_CELL) break;
                        ram_hits[path[i]]++;
                    }
                }
            }
        }
    }
    std::cout << "Total boulders (w1-25): " << total_b << ", core-hitting: " << total_core_b
              << " (" << (100.0 * total_core_b / total_b) << "%)\n";
    std::cout << "\nTop cells by core_boulder hits (z >= 1):\n";
    std::vector<int> cells;
    for (int i = 0; i < NCELLS; ++i) if (core_b[i] > 0) cells.push_back(i);
    std::sort(cells.begin(), cells.end(), [&](int a, int b) { return core_b[a] > core_b[b]; });
    for (int i = 0; i < std::min((int)cells.size(), 40); ++i) {
        int id = cells[i], x, y, z;
        idx_coords(id, x, y, z);
        double eff = 100.0 * core_b[id] / (core_b[id] + miss_b[id]);
        std::cout << "  (" << std::setw(2) << x << "," << std::setw(2) << y << "," << z << ") "
                  << "core_b=" << std::setw(6) << core_b[id]
                  << " miss_b=" << std::setw(6) << miss_b[id]
                  << " eff=" << std::fixed << std::setprecision(1) << eff << "%"
                  << " ram=" << ram_hits[id] << " fire=" << all_f[id] << "\n";
    }
    std::cout << "\nz=0 ring comparison (Chebyshev dist r from core center 11.5, 11.5 -> max(|x-11.5|,|y-11.5|)):\n";
    for (int r = 3; r <= 11; ++r) {
        // r=3 means x in 8..15 border (|x-11.5|=3.5)
        long long rb = 0, rmb = 0, rram = 0, rfire = 0;
        int cnt = 0;
        for (int y = 0; y < GY; ++y) {
            for (int x = 0; x < GX; ++x) {
                int cheb = (int)std::floor(std::max(std::abs(x - 11.5), std::abs(y - 11.5)));
                if (cheb == r) {
                    int id = cell_idx(x, y, 0);
                    cnt++;
                    rb += core_b[id];
                    rmb += miss_b[id];
                    rram += ram_hits[id];
                    rfire += all_f[id];
                }
            }
        }
        std::cout << "  ring r=" << std::setw(2) << r << " (cells=" << std::setw(2) << cnt << "): "
                  << "ram=" << std::setw(6) << rram
                  << " core_b=" << std::setw(6) << rb
                  << " miss_b=" << std::setw(6) << rmb
                  << " fire=" << std::setw(6) << rfire << "\n";
    }
}

int main(int argc, char **argv) {
    init_neighbors();
    if (argc >= 2 && std::string(argv[1]) == "--analyze") {
        int ns = (argc >= 3) ? std::stoi(argv[2]) : 500;
        run_analysis(ns);
        return 0;
    }
    std::string path = (argc >= 2) ? argv[1] : "fort.json";
    int nsieges = (argc >= 3) ? std::stoi(argv[2]) : 500;

    std::vector<BlockSpec> blocks;
    std::string err;
    if (!load_fort_json(path, blocks, err)) {
        std::cerr << "INVALID JSON: " << err << "\n";
        return 1;
    }
    int init_cost = 0;
    if (!validate_fort(blocks, err, init_cost)) {
        std::cerr << "INVALID FORT: " << err << "\n";
        return 1;
    }

    std::vector<PreSiege> sieges;
    sieges.reserve(nsieges);
    for (int i = 0; i < nsieges; ++i) {
        sieges.push_back(generate_siege(424242 + i));
    }

    auto st = evaluate_fort(blocks, init_cost, sieges);
    std::cout << std::fixed << std::setprecision(3)
              << "VALID | blocks=" << blocks.size()
              << " | cost=" << init_cost << " (repair=" << (1000 - init_cost) << ")"
              << " | avg_waves=" << st.avg_waves << " +/- " << st.std_err
              << " | b_die=" << st.boulder_deaths << " r_die=" << st.ram_deaths
              << " | coins_end=" << st.avg_coins_left
              << " | burned=" << st.avg_wood_burned << "\n";
    return 0;
}
