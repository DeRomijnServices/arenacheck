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

struct BlockSpec {
    int x, y, z;
    int type; // 1=wood, 2=stone, 3=iron
};

static inline int block_cost(int type) {
    if (type == 1) return 1;
    if (type == 2) return 3;
    return 14;
}

static inline int block_max_hp(int type) {
    if (type == 1) return 30;
    if (type == 2) return 80;
    return 240;
}

static inline int idx3(int x, int y, int z) {
    return (z * 24 + y) * 24 + x;
}

static inline bool in_grid(int x, int y, int z) {
    return x >= 0 && x < 24 && y >= 0 && y < 24 && z >= 0 && z < 10;
}

static inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline bool is_top_of_core(int x, int y, int z) {
    return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12);
}

// Parse simple fort.json
bool load_fort(const std::string& path, std::vector<BlockSpec>& out, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "Cannot open file"; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();

    out.clear();
    size_t pos = s.find("\"blocks\"");
    if (pos == std::string::npos) { err = "Missing blocks key"; return false; }
    pos = s.find('[', pos);
    if (pos == std::string::npos) { err = "Missing ["; return false; }

    while (true) {
        size_t ob = s.find('{', pos);
        if (ob == std::string::npos) break;
        size_t cb = s.find('}', ob);
        if (cb == std::string::npos) { err = "Unclosed {"; return false; }
        std::string item = s.substr(ob, cb - ob + 1);

        auto get_int = [&](const std::string& key, int& val) -> bool {
            size_t kp = item.find("\"" + key + "\"");
            if (kp == std::string::npos) return false;
            kp = item.find(':', kp);
            if (kp == std::string::npos) return false;
            kp++;
            while (kp < item.size() && (item[kp] == ' ' || item[kp] == '\t' || item[kp] == '\n')) kp++;
            size_t endp = kp;
            if (endp < item.size() && item[endp] == '-') endp++;
            while (endp < item.size() && isdigit(item[endp])) endp++;
            if (endp == kp) return false;
            val = std::stoi(item.substr(kp, endp - kp));
            return true;
        };

        int x = 0, y = 0, z = 0, t = 0;
        if (!get_int("x", x) || !get_int("y", y) || !get_int("z", z)) {
            err = "Missing x/y/z";
            return false;
        }
        if (item.find("\"wood\"") != std::string::npos) t = 1;
        else if (item.find("\"stone\"") != std::string::npos) t = 2;
        else if (item.find("\"iron\"") != std::string::npos) t = 3;
        else { err = "Unknown block type"; return false; }

        out.push_back({x, y, z, t});
        pos = cb + 1;
    }
    return true;
}

struct GridState {
    uint8_t type[24 * 24 * 10];
    int16_t hp[24 * 24 * 10];
    uint8_t dist[24 * 24 * 10];

    void clear() {
        std::fill(type, type + 5760, 0);
        std::fill(hp, hp + 5760, 0);
    }

    int enforce_support() {
        std::fill(dist, dist + 5760, 255);
        int q0[5760], q1[5760], q2[5760];
        int n0 = 0, n1 = 0, n2 = 0;

        for (int y = 0; y < 24; ++y) {
            for (int x = 0; x < 24; ++x) {
                int id0 = idx3(x, y, 0);
                if (type[id0] != 0) {
                    dist[id0] = 0;
                    q0[n0++] = id0;
                }
            }
        }
        for (int y = 11; y <= 12; ++y) {
            for (int x = 11; x <= 12; ++x) {
                int idc = idx3(x, y, 2);
                if (type[idc] != 0 && dist[idc] > 0) {
                    dist[idc] = 0;
                    q0[n0++] = idc;
                }
            }
        }

        const int dx[4] = {1, -1, 0, 0};
        const int dy[4] = {0, 0, 1, -1};

        auto expand_up_and_side = [&](int* q_cur, int& n_cur, int* q_next, int* n_next, uint8_t d_cur) {
            for (int i = 0; i < n_cur; ++i) {
                int id = q_cur[i];
                if (dist[id] != d_cur) continue;
                int x = id % 24;
                int y = (id / 24) % 24;
                int z = id / 576;

                // Straight up for 0 cost
                if (z + 1 < 10) {
                    int up_id = id + 576;
                    if (type[up_id] != 0 && dist[up_id] > d_cur) {
                        dist[up_id] = d_cur;
                        q_cur[n_cur++] = up_id;
                    }
                }
                // Sideways for +1 cost
                if (q_next != nullptr) {
                    for (int dir = 0; dir < 4; ++dir) {
                        int nx = x + dx[dir];
                        int ny = y + dy[dir];
                        if (nx >= 0 && nx < 24 && ny >= 0 && ny < 24) {
                            int nid = idx3(nx, ny, z);
                            if (type[nid] != 0 && dist[nid] > d_cur + 1) {
                                dist[nid] = d_cur + 1;
                                q_next[(*n_next)++] = nid;
                            }
                        }
                    }
                }
            }
        };

        expand_up_and_side(q0, n0, q1, &n1, 0);
        expand_up_and_side(q1, n1, q2, &n2, 1);
        expand_up_and_side(q2, n2, nullptr, nullptr, 2);

        int removed = 0;
        for (int i = 0; i < 5760; ++i) {
            if (type[i] != 0 && dist[i] > 2) {
                type[i] = 0;
                hp[i] = 0;
                removed++;
            }
        }
        return removed;
    }
};

bool validate_fort(const std::vector<BlockSpec>& blocks, int& out_cost, std::string& err) {
    GridState g;
    g.clear();
    out_cost = 0;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i];
        if (!in_grid(b.x, b.y, b.z)) { err = "Block outside grid"; return false; }
        if (is_core(b.x, b.y, b.z)) { err = "Block inside core"; return false; }
        if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) {
            err = "Block in clear zone around core at z=0";
            return false;
        }
        int id = idx3(b.x, b.y, b.z);
        if (g.type[id] != 0) { err = "Duplicate block at cell"; return false; }
        g.type[id] = (uint8_t)b.type;
        g.hp[id] = (int16_t)block_max_hp(b.type);
        out_cost += block_cost(b.type);
    }
    if (out_cost > 1000) { err = "Over budget: " + std::to_string(out_cost); return false; }
    int unsup = g.enforce_support();
    if (unsup > 0) { err = "Unsupported blocks: " + std::to_string(unsup); return false; }
    return true;
}

struct Cell3 { int x, y, z; };

void trace_parabola(double x0, double y0, double xt, double yt, double h_mid, std::vector<Cell3>& cells) {
    cells.clear();
    double a = 3.0 - 4.0 * h_mid;
    double b = 4.0 * h_mid - 2.5;
    double c = 0.5;
    // Root > 0 where a*t^2 + b*t + c = 0 (since a < 0, c > 0, unique positive root)
    double disc0 = b * b - 4.0 * a * c;
    double t_end = (-b - std::sqrt(disc0)) / (2.0 * a); // a < 0 so (-b - sqrt) / (2a) > 0

    double ts[128];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = t_end;

    double dx = xt - x0;
    if (std::abs(dx) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - x0) / dx;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    double dy = yt - y0;
    if (std::abs(dy) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - y0) / dy;
            if (t > 1e-12 && t < t_end - 1e-12) ts[nt++] = t;
        }
    }
    for (int k = 1; k <= 10; ++k) {
        double cc = c - k;
        double disc = b * b - 4.0 * a * cc;
        if (disc > 0.0) {
            double sd = std::sqrt(disc);
            double t1 = (-b + sd) / (2.0 * a);
            double t2 = (-b - sd) / (2.0 * a);
            if (t1 > 1e-12 && t1 < t_end - 1e-12) ts[nt++] = t1;
            if (t2 > 1e-12 && t2 < t_end - 1e-12) ts[nt++] = t2;
        }
    }

    std::sort(ts, ts + nt);
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        double xm = x0 + tm * dx;
        double ym = y0 + tm * dy;
        double zm = (a * tm + b) * tm + c;
        int ix = (int)std::floor(xm);
        int iy = (int)std::floor(ym);
        int iz = (int)std::floor(zm);
        if (in_grid(ix, iy, iz)) {
            if (cells.empty() || cells.back().x != ix || cells.back().y != iy || cells.back().z != iz) {
                cells.push_back({ix, iy, iz});
            }
        }
    }
}

void trace_ram(double x0, double y0, double xt, double yt, std::vector<Cell3>& cells) {
    cells.clear();
    double ts[64];
    int nt = 0;
    ts[nt++] = 0.0;
    ts[nt++] = 1.0;
    double dx = xt - x0;
    if (std::abs(dx) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - x0) / dx;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    double dy = yt - y0;
    if (std::abs(dy) > 1e-12) {
        for (int k = 0; k <= 24; ++k) {
            double t = (k - y0) / dy;
            if (t > 1e-12 && t < 1.0 - 1e-12) ts[nt++] = t;
        }
    }
    std::sort(ts, ts + nt);
    for (int i = 0; i + 1 < nt; ++i) {
        if (ts[i + 1] - ts[i] < 1e-11) continue;
        double tm = 0.5 * (ts[i] + ts[i + 1]);
        int ix = (int)std::floor(x0 + tm * dx);
        int iy = (int)std::floor(y0 + tm * dy);
        if (in_grid(ix, iy, 0)) {
            if (cells.empty() || cells.back().x != ix || cells.back().y != iy) {
                cells.push_back({ix, iy, 0});
            }
        }
    }
}

struct Shot {
    int kind; // 0=boulder, 1=fire, 2=ram
    std::vector<Cell3> path;
};

struct PrecomputedSiege {
    std::vector<Shot> waves[41]; // 1..40
};

void generate_siege(uint64_t seed, PrecomputedSiege& s) {
    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<int> edge_dist(0, 3);
    std::uniform_real_distribution<double> edge_pos(0.5, 23.5);
    std::uniform_real_distribution<double> h_dist(3.0, 9.0);
    std::normal_distribution<double> b_err(0.0, 1.6);
    std::normal_distribution<double> f_err(0.0, 2.4);
    std::uniform_real_distribution<double> ram_t(11.1, 12.9);

    auto sample_edge = [&](double& x0, double& y0) {
        int e = edge_dist(rng);
        double u = edge_pos(rng);
        if (e == 0) { x0 = 0.0; y0 = u; }
        else if (e == 1) { x0 = 24.0; y0 = u; }
        else if (e == 2) { x0 = u; y0 = 0.0; }
        else { x0 = u; y0 = 24.0; }
    };

    for (int n = 1; n <= 40; ++n) {
        auto& w = s.waves[n];
        w.clear();
        int nb = 4 + n;
        int nf = (n % 2 == 0) ? n : 0;
        for (int i = 0; i < nb; ++i) {
            Shot sh;
            sh.kind = 0;
            double x0, y0;
            sample_edge(x0, y0);
            double xt = 12.0 + b_err(rng);
            double yt = 12.0 + b_err(rng);
            double hm = h_dist(rng);
            trace_parabola(x0, y0, xt, yt, hm, sh.path);
            w.push_back(std::move(sh));
        }
        for (int i = 0; i < nf; ++i) {
            Shot sh;
            sh.kind = 1;
            double x0, y0;
            sample_edge(x0, y0);
            double xt = 12.0 + f_err(rng);
            double yt = 12.0 + f_err(rng);
            double hm = h_dist(rng);
            trace_parabola(x0, y0, xt, yt, hm, sh.path);
            w.push_back(std::move(sh));
        }
        std::shuffle(w.begin(), w.end(), rng);
        if (n % 3 == 0) {
            for (int i = 0; i < 2; ++i) {
                Shot sh;
                sh.kind = 2;
                double x0, y0;
                sample_edge(x0, y0);
                double xt = ram_t(rng);
                double yt = ram_t(rng);
                trace_ram(x0, y0, xt, yt, sh.path);
                w.push_back(std::move(sh));
            }
        }
    }
}

int simulate_one(const std::vector<BlockSpec>& fort, int initial_cost, const PrecomputedSiege& siege,
                 int* fail_cause = nullptr) {
    GridState g;
    g.clear();
    for (const auto& b : fort) {
        int id = idx3(b.x, b.y, b.z);
        g.type[id] = (uint8_t)b.type;
        g.hp[id] = (int16_t)block_max_hp(b.type);
    }
    int coins = 1000 - initial_cost;
    int core_hp = 100;

    // Fire neighbor order: up, +x, -x, +y, -y, down
    const int fdx[6] = {0, 1, -1, 0, 0, 0};
    const int fdy[6] = {0, 0, 0, 1, -1, 0};
    const int fdz[6] = {1, 0, 0, 0, 0, -1};

    for (int n = 1; n <= 40; ++n) {
        int boulder_dmg = 60 + 6 * n;
        int ram_dmg = 200 + 20 * n;

        for (const auto& sh : siege.waves[n]) {
            if (sh.kind == 0 || sh.kind == 2) {
                int dmg = (sh.kind == 0) ? boulder_dmg : ram_dmg;
                for (const auto& c : sh.path) {
                    if (is_core(c.x, c.y, c.z)) {
                        core_hp -= dmg;
                        if (core_hp <= 0) {
                            if (fail_cause) *fail_cause = sh.kind;
                            return n - 1;
                        }
                        break;
                    }
                    int id = idx3(c.x, c.y, c.z);
                    if (g.type[id] != 0) {
                        if (dmg < g.hp[id]) {
                            g.hp[id] -= (int16_t)dmg;
                            break;
                        } else {
                            dmg -= g.hp[id];
                            g.type[id] = 0;
                            g.hp[id] = 0;
                            g.enforce_support();
                            if (dmg <= 0) break;
                        }
                    }
                }
            } else {
                // Fire pot
                for (const auto& c : sh.path) {
                    if (is_core(c.x, c.y, c.z)) {
                        break;
                    }
                    int id = idx3(c.x, c.y, c.z);
                    if (g.type[id] != 0) {
                        if (g.type[id] == 1) {
                            // Wood! BFS up to 8 blocks
                            int q[8];
                            int head = 0, tail = 0;
                            q[tail++] = id;
                            g.type[id] = 0;
                            g.hp[id] = 0;
                            while (head < tail && tail < 8) {
                                int uid = q[head++];
                                int ux = uid % 24;
                                int uy = (uid / 24) % 24;
                                int uz = uid / 576;
                                for (int d = 0; d < 6; ++d) {
                                    int nx = ux + fdx[d];
                                    int ny = uy + fdy[d];
                                    int nz = uz + fdz[d];
                                    if (in_grid(nx, ny, nz)) {
                                        int nid = idx3(nx, ny, nz);
                                        if (g.type[nid] == 1) {
                                            g.type[nid] = 0;
                                            g.hp[nid] = 0;
                                            q[tail++] = nid;
                                            if (tail == 8) break;
                                        }
                                    }
                                }
                            }
                            g.enforce_support();
                        }
                        break;
                    }
                }
            }
        }

        // Repair walk after wave n
        if (n < 40 && coins > 0) {
            for (const auto& b : fort) {
                int id = idx3(b.x, b.y, b.z);
                if (g.type[id] != 0) continue;
                int c = block_cost(b.type);
                if (coins < c) continue;
                bool sup_below = (b.z == 0) ||
                                 is_top_of_core(b.x, b.y, b.z) ||
                                 (g.type[idx3(b.x, b.y, b.z - 1)] != 0);
                if (sup_below) {
                    coins -= c;
                    g.type[id] = (uint8_t)b.type;
                    g.hp[id] = (int16_t)block_max_hp(b.type);
                }
            }
        }
    }
    if (fail_cause) *fail_cause = -1;
    return 40;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: ./sim fort.json [num_sieges=500] [seed=42]\n";
        return 1;
    }
    std::string path = argv[1];
    int num_sieges = (argc >= 3) ? std::stoi(argv[2]) : 500;
    uint64_t base_seed = (argc >= 4) ? std::stoull(argv[3]) : 12345ULL;

    std::vector<BlockSpec> fort;
    std::string err;
    if (!load_fort(path, fort, err)) {
        std::cerr << "INVALID JSON: " << err << "\n";
        return 1;
    }
    int init_cost = 0;
    if (!validate_fort(fort, init_cost, err)) {
        std::cerr << "INVALID FORT: " << err << "\n";
        return 1;
    }

    double sum = 0.0, sum_sq = 0.0;
    int boulder_fails = 0, ram_fails = 0, survived_all = 0;
    PrecomputedSiege siege;
    for (int i = 0; i < num_sieges; ++i) {
        generate_siege(base_seed + i * 999983ULL, siege);
        int cause = -1;
        int sc = simulate_one(fort, init_cost, siege, &cause);
        sum += sc;
        sum_sq += (double)sc * sc;
        if (cause == 0) boulder_fails++;
        else if (cause == 2) ram_fails++;
        else survived_all++;
    }
    double mean = sum / num_sieges;
    double var = (sum_sq / num_sieges) - mean * mean;
    double se = std::sqrt(std::max(0.0, var) / num_sieges);

    std::cout << std::fixed << std::setprecision(3)
              << "Valid! Blocks=" << fort.size()
              << " Cost=" << init_cost
              << " RepairPool=" << (1000 - init_cost)
              << " Mean=" << mean << " (SE=" << se << ")"
              << " [BoulderKill=" << boulder_fails
              << " RamKill=" << ram_fails
              << " Surv40=" << survived_all << "]\n";
    return 0;
}
