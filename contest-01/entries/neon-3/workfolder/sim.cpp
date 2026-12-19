#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <queue>
#include <random>
#include <sstream>
#include <string>
#include <vector>

struct BlockSpec {
    int x, y, z;
    int type; // 0 = wood, 1 = stone, 2 = iron
};

static const int COST[3] = {1, 3, 14};
static const int MAX_HP[3] = {30, 80, 240};

inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

inline bool in_grid(int x, int y, int z) {
    return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10;
}

inline int idx(int x, int y, int z) {
    return (z * 24 + y) * 24 + x;
}

struct FortState {
    int8_t type[24 * 24 * 10]; // -1 if empty, 0/1/2 otherwise
    int16_t hp[24 * 24 * 10];

    void clear() {
        memset(type, -1, sizeof(type));
        memset(hp, 0, sizeof(hp));
    }

    // Returns number of collapsed blocks
    int check_support() {
        uint8_t steps[24 * 24 * 10];
        int collapsed = 0;
        for (int z = 0; z < 10; ++z) {
            int base = z * 576;
            for (int y = 0; y < 24; ++y) {
                for (int x = 0; x < 24; ++x) {
                    int id = base + y * 24 + x;
                    if (type[id] < 0) {
                        steps[id] = 99;
                        continue;
                    }
                    if (z == 0) {
                        steps[id] = 0;
                    } else if (z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12)) {
                        steps[id] = 0;
                    } else {
                        steps[id] = steps[id - 576]; // already <=2 or 99
                    }
                }
            }
            if (z > 0) {
                // Two sideways relaxation passes
                for (int pass = 0; pass < 2; ++pass) {
                    uint8_t next_s[576];
                    memcpy(next_s, steps + base, 576);
                    for (int y = 0; y < 24; ++y) {
                        for (int x = 0; x < 24; ++x) {
                            int loc = y * 24 + x;
                            int id = base + loc;
                            if (type[id] < 0) continue;
                            uint8_t best = steps[id];
                            if (x > 0 && steps[id - 1] + 1 < best) best = steps[id - 1] + 1;
                            if (x < 23 && steps[id + 1] + 1 < best) best = steps[id + 1] + 1;
                            if (y > 0 && steps[id - 24] + 1 < best) best = steps[id - 24] + 1;
                            if (y < 23 && steps[id + 24] + 1 < best) best = steps[id + 24] + 1;
                            next_s[loc] = best;
                        }
                    }
                    memcpy(steps + base, next_s, 576);
                }
                for (int loc = 0; loc < 576; ++loc) {
                    int id = base + loc;
                    if (type[id] >= 0 && steps[id] > 2) {
                        type[id] = -1;
                        hp[id] = 0;
                        steps[id] = 99;
                        collapsed++;
                    }
                }
            }
        }
        return collapsed;
    }
};

struct Cell {
    int8_t x, y, z;
};

struct Shot {
    int kind; // 0 = boulder, 1 = fire, 2 = ram
    int dmg;
    std::vector<Cell> cells;
};

struct Wave {
    std::vector<Shot> shots;
};

struct Siege {
    Wave waves[40];
};

static void random_edge_point(std::mt19937_64& rng, double& x0, double& y0) {
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> u_dist(0.5, 23.5);
    int e = edge_dist(rng);
    double u = u_dist(rng);
    if (e == 0) { x0 = 0.0; y0 = u; }
    else if (e == 1) { x0 = 24.0; y0 = u; }
    else if (e == 2) { x0 = u; y0 = 0.0; }
    else { x0 = u; y0 = 24.0; }
}

static void trace_parabola(double x0, double y0, double xt, double yt, double z_mid, std::vector<Cell>& out) {
    double a = 3.0 - 4.0 * z_mid;
    double b = 4.0 * z_mid - 2.5;
    double c = 0.5;
    // Positive root of a*t^2 + b*t + c = 0 (a < 0)
    double disc = b * b - 4.0 * a * c;
    double t_max = (-b - std::sqrt(disc)) / (2.0 * a);

    double dx = xt - x0;
    double dy = yt - y0;

    std::vector<double> ts;
    ts.reserve(80);
    ts.push_back(0.0);
    ts.push_back(t_max);

    if (std::abs(dx) > 1e-9) {
        for (int xi = 0; xi <= 24; ++xi) {
            double t = (xi - x0) / dx;
            if (t > 0.0 && t < t_max) ts.push_back(t);
        }
    }
    if (std::abs(dy) > 1e-9) {
        for (int yi = 0; yi <= 24; ++yi) {
            double t = (yi - y0) / dy;
            if (t > 0.0 && t < t_max) ts.push_back(t);
        }
    }
    for (int zi = 0; zi <= 10; ++zi) {
        double d = b * b - 4.0 * a * (c - zi);
        if (d > 0.0) {
            double sd = std::sqrt(d);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > 0.0 && t1 < t_max) ts.push_back(t1);
            if (t2 > 0.0 && t2 < t_max) ts.push_back(t2);
        }
    }

    std::sort(ts.begin(), ts.end());
    out.clear();
    int px = -1, py = -1, pz = -1;
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double x = x0 + tm * dx;
        double y = y0 + tm * dy;
        double z = (a * tm + b) * tm + c;
        int ix = (int)std::floor(x);
        int iy = (int)std::floor(y);
        int iz = (int)std::floor(z);
        if (in_grid(ix, iy, iz)) {
            if (ix != px || iy != py || iz != pz) {
                out.push_back({(int8_t)ix, (int8_t)iy, (int8_t)iz});
                px = ix; py = iy; pz = iz;
            }
        }
    }
}

static void trace_ram(double x0, double y0, double xt, double yt, std::vector<Cell>& out) {
    double dx = xt - x0;
    double dy = yt - y0;
    std::vector<double> ts;
    ts.reserve(60);
    ts.push_back(0.0);
    ts.push_back(1.0);
    if (std::abs(dx) > 1e-9) {
        for (int xi = 0; xi <= 24; ++xi) {
            double t = (xi - x0) / dx;
            if (t > 0.0 && t < 1.0) ts.push_back(t);
        }
    }
    if (std::abs(dy) > 1e-9) {
        for (int yi = 0; yi <= 24; ++yi) {
            double t = (yi - y0) / dy;
            if (t > 0.0 && t < 1.0) ts.push_back(t);
        }
    }
    std::sort(ts.begin(), ts.end());
    out.clear();
    int px = -1, py = -1;
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx);
        int iy = (int)std::floor(y0 + tm * dy);
        if (in_grid(ix, iy, 0)) {
            if (ix != px || iy != py) {
                out.push_back({(int8_t)ix, (int8_t)iy, 0});
                px = ix; py = iy;
            }
        }
    }
}

static void generate_sieges(int num_sieges, uint64_t seed, std::vector<Siege>& sieges) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> zmid_dist(3.0, 9.0);
    std::normal_distribution<double> b_err(0.0, 1.6);
    std::normal_distribution<double> f_err(0.0, 2.4);
    std::uniform_real_distribution<double> ram_t(11.1, 12.9);

    sieges.resize(num_sieges);
    for (int s = 0; s < num_sieges; ++s) {
        for (int w = 1; w <= 40; ++w) {
            auto& shots = sieges[s].waves[w - 1].shots;
            shots.clear();
            int n_boulders = 4 + w;
            int n_fire = (w % 2 == 0) ? w : 0;
            int n_bf = n_boulders + n_fire;
            std::vector<int> order(n_bf);
            for (int i = 0; i < n_boulders; ++i) order[i] = 0;
            for (int i = n_boulders; i < n_bf; ++i) order[i] = 1;
            std::shuffle(order.begin(), order.end(), rng);

            for (int kind : order) {
                Shot sh;
                sh.kind = kind;
                sh.dmg = (kind == 0) ? (60 + 6 * w) : 0;
                double x0, y0;
                random_edge_point(rng, x0, y0);
                double xt = 12.0 + (kind == 0 ? b_err(rng) : f_err(rng));
                double yt = 12.0 + (kind == 0 ? b_err(rng) : f_err(rng));
                double zm = zmid_dist(rng);
                trace_parabola(x0, y0, xt, yt, zm, sh.cells);
                shots.push_back(std::move(sh));
            }
            if (w % 3 == 0) {
                for (int r = 0; r < 2; ++r) {
                    Shot sh;
                    sh.kind = 2;
                    sh.dmg = 200 + 20 * w;
                    double x0, y0;
                    random_edge_point(rng, x0, y0);
                    double xt = ram_t(rng);
                    double yt = ram_t(rng);
                    trace_ram(x0, y0, xt, yt, sh.cells);
                    shots.push_back(std::move(sh));
                }
            }
        }
    }
}

struct SimStats {
    double avg_score;
    double std_err;
    double avg_repair_left;
    double avg_collapsed;
    double avg_burned;
    double pct_killed_by_ram;
    double pct_killed_by_boulder;
    int min_score;
    int max_score;
};

static SimStats evaluate_fort(const std::vector<BlockSpec>& blocks, const std::vector<Siege>& sieges, bool verbose = false) {
    FortState init;
    init.clear();
    int total_cost = 0;
    for (const auto& b : blocks) {
        if (!in_grid(b.x, b.y, b.z) || is_core(b.x, b.y, b.z)) {
            std::cerr << "INVALID: out of bounds or in core\n";
            exit(1);
        }
        int id = idx(b.x, b.y, b.z);
        if (init.type[id] >= 0) {
            std::cerr << "INVALID: duplicate cell\n";
            exit(1);
        }
        init.type[id] = b.type;
        init.hp[id] = MAX_HP[b.type];
        total_cost += COST[b.type];
    }
    if (total_cost > 1000) {
        std::cerr << "INVALID: over budget (" << total_cost << ")\n";
        exit(1);
    }
    FortState test_sup = init;
    if (test_sup.check_support() > 0) {
        std::cerr << "INVALID: unsupported block\n";
        exit(1);
    }

    int init_coins = 1000 - total_cost;
    int n_sieges = (int)sieges.size();
    std::vector<int> scores(n_sieges);
    double sum_score = 0, sum_repair = 0, sum_coll = 0, sum_burn = 0;
    int kill_ram = 0, kill_boulder = 0;
    int min_s = 40, max_s = 0;

    static const int DX[6] = {0, 1, -1, 0, 0, 0};
    static const int DY[6] = {0, 0, 0, 1, -1, 0};
    static const int DZ[6] = {1, 0, 0, 0, 0, -1};

    for (int s = 0; s < n_sieges; ++s) {
        FortState st = init;
        int coins = init_coins;
        int core_hp = 100;
        int survived = 0;
        int collapsed_s = 0;
        int burned_s = 0;
        int killer = -1;

        for (int w = 0; w < 40; ++w) {
            for (const auto& sh : sieges[s].waves[w].shots) {
                if (core_hp <= 0) break;
                if (sh.kind == 1) {
                    // Fire pot
                    for (const auto& c : sh.cells) {
                        if (is_core(c.x, c.y, c.z)) break; // stops or doesn't matter
                        int id = idx(c.x, c.y, c.z);
                        if (st.type[id] >= 0) {
                            if (st.type[id] == 0) {
                                // BFS up to 8 wood blocks
                                int q[8];
                                int qh = 0, qt = 0;
                                st.type[id] = -1;
                                st.hp[id] = 0;
                                q[qt++] = id;
                                while (qh < qt && qt < 8) {
                                    int cur = q[qh++];
                                    int cz = cur / 576;
                                    int rem = cur % 576;
                                    int cy = rem / 24;
                                    int cx = rem % 24;
                                    for (int d = 0; d < 6 && qt < 8; ++d) {
                                        int nx = cx + DX[d], ny = cy + DY[d], nz = cz + DZ[d];
                                        if (in_grid(nx, ny, nz)) {
                                            int nid = idx(nx, ny, nz);
                                            if (st.type[nid] == 0) {
                                                st.type[nid] = -1;
                                                st.hp[nid] = 0;
                                                q[qt++] = nid;
                                            }
                                        }
                                    }
                                }
                                burned_s += qt;
                                collapsed_s += st.check_support();
                            }
                            break;
                        }
                    }
                } else {
                    // Boulder (0) or Ram (2)
                    int dmg = sh.dmg;
                    for (const auto& c : sh.cells) {
                        if (is_core(c.x, c.y, c.z)) {
                            core_hp -= dmg;
                            if (core_hp <= 0) {
                                killer = sh.kind;
                            }
                            break;
                        }
                        int id = idx(c.x, c.y, c.z);
                        if (st.type[id] >= 0) {
                            if (st.hp[id] > dmg) {
                                st.hp[id] -= dmg;
                                dmg = 0;
                                break;
                            } else {
                                dmg -= st.hp[id];
                                st.type[id] = -1;
                                st.hp[id] = 0;
                                collapsed_s += st.check_support();
                                if (dmg == 0) break;
                            }
                        }
                    }
                }
            }
            if (core_hp <= 0) break;
            survived = w + 1;

            // Repair phase
            if (coins > 0) {
                for (const auto& b : blocks) {
                    int id = idx(b.x, b.y, b.z);
                    if (st.type[id] < 0) {
                        int cost = COST[b.type];
                        if (coins >= cost) {
                            bool can_place = (b.z == 0) ||
                                (b.z == 2 && (b.x == 11 || b.x == 12) && (b.y == 11 || b.y == 12)) ||
                                (st.type[id - 576] >= 0);
                            if (can_place) {
                                st.type[id] = b.type;
                                st.hp[id] = MAX_HP[b.type];
                                coins -= cost;
                            }
                        }
                    }
                }
            }
        }
        scores[s] = survived;
        sum_score += survived;
        sum_repair += coins;
        sum_coll += collapsed_s;
        sum_burn += burned_s;
        if (killer == 2) kill_ram++;
        else if (killer == 0) kill_boulder++;
        if (survived < min_s) min_s = survived;
        if (survived > max_s) max_s = survived;
    }

    double avg = sum_score / n_sieges;
    double var = 0.0;
    for (int sc : scores) var += (sc - avg) * (sc - avg);
    double se = std::sqrt(var / (n_sieges * (double)std::max(1, n_sieges - 1)));

    if (verbose) {
        printf("Cost: %d (repair: %d) | Score: %.3f +/- %.3f [min=%d, max=%d] | RamKill: %.1f%% BoulderKill: %.1f%% | LeftCoins: %.1f | Coll: %.1f | Burn: %.1f\n",
            total_cost, init_coins, avg, se, min_s, max_s,
            100.0 * kill_ram / n_sieges, 100.0 * kill_boulder / n_sieges,
            sum_repair / n_sieges, sum_coll / n_sieges, sum_burn / n_sieges);
    }

    return {avg, se, sum_repair / n_sieges, sum_coll / n_sieges, sum_burn / n_sieges,
            100.0 * kill_ram / n_sieges, 100.0 * kill_boulder / n_sieges, min_s, max_s};
}

static std::vector<BlockSpec> load_fort_json(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Cannot open " << path << "\n";
        exit(1);
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string s = ss.str();
    std::vector<BlockSpec> blocks;

    size_t pos = 0;
    while (true) {
        size_t ob = s.find('{', pos);
        if (ob == std::string::npos) break;
        if (ob == s.find('{', 0)) { pos = ob + 1; continue; } // skip outer {
        size_t cb = s.find('}', ob);
        if (cb == std::string::npos) break;
        std::string obj = s.substr(ob, cb - ob + 1);
        pos = cb + 1;

        auto get_int = [&](const std::string& key) -> int {
            size_t k = obj.find("\"" + key + "\"");
            if (k == std::string::npos) return -1;
            size_t colon = obj.find(':', k);
            return std::atoi(obj.c_str() + colon + 1);
        };
        int x = get_int("x");
        int y = get_int("y");
        int z = get_int("z");
        int t = -1;
        if (obj.find("\"wood\"") != std::string::npos) t = 0;
        else if (obj.find("\"stone\"") != std::string::npos) t = 1;
        else if (obj.find("\"iron\"") != std::string::npos) t = 2;
        if (x >= 0 && y >= 0 && z >= 0 && t >= 0) {
            blocks.push_back({x, y, z, t});
        }
    }
    return blocks;
}

int main(int argc, char** argv) {
    std::string path = (argc > 1) ? argv[1] : "fort.json";
    int n_sieges = (argc > 2) ? std::atoi(argv[2]) : 200;
    uint64_t seed = (argc > 3) ? std::strtoull(argv[3], nullptr, 10) : 42;

    auto blocks = load_fort_json(path);
    std::vector<Siege> sieges;
    generate_sieges(n_sieges, seed, sieges);
    evaluate_fort(blocks, sieges, true);
    return 0;
}
