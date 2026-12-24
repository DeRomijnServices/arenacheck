#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

enum BlockType : uint8_t {
    EMPTY = 0,
    WOOD = 1,
    STONE = 2,
    IRON = 3
};

static inline int block_cost(BlockType t) {
    if (t == WOOD) return 1;
    if (t == STONE) return 3;
    if (t == IRON) return 14;
    return 0;
}

static inline int block_max_hp(BlockType t) {
    if (t == WOOD) return 30;
    if (t == STONE) return 80;
    if (t == IRON) return 240;
    return 0;
}

struct BlockSpec {
    int x, y, z;
    BlockType type;
};

static inline bool is_core(int x, int y, int z) {
    return (x == 11 || x == 12) && (y == 11 || y == 12) && (z == 0 || z == 1);
}

static inline bool is_on_core_top(int x, int y, int z) {
    return z == 2 && (x == 11 || x == 12) && (y == 11 || y == 12);
}

struct GridState {
    uint8_t type[24][24][10];
    int16_t hp[24][24][10];

    int check_support() {
        int collapsed = 0;
        uint8_t dist[24][24];
        for (int z = 0; z < 10; ++z) {
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (type[x][y][z] == EMPTY) {
                        dist[x][y] = 99;
                        continue;
                    }
                    if (z == 0 || is_on_core_top(x, y, z)) {
                        dist[x][y] = 0;
                    } else if (type[x][y][z - 1] != EMPTY) {
                        // dist from z-1 is already stored? Wait: we overwrite dist[x][y] each layer!
                        // Wait! We need prev_dist[x][y] from z-1!
                        dist[x][y] = 99; // placeholder, see below
                    } else {
                        dist[x][y] = 99;
                    }
                }
            }
        }
        return collapsed;
    }
};

struct Simulator {
    uint8_t type[24][24][10];
    int16_t hp[24][24][10];

    // Stat counters
    long long collapsed_blocks = 0;
    long long burned_blocks = 0;
    long long ram_core_dmg = 0;
    long long boulder_core_dmg = 0;
    long long death_by_ram = 0;
    long long death_by_boulder = 0;
    long long coins_left_at_death = 0;

    int enforce_support() {
        int removed = 0;
        uint8_t prev_dist[24][24];
        uint8_t cur_dist[24][24];
        memset(prev_dist, 99, sizeof(prev_dist));

        static const int dx[4] = {1, -1, 0, 0};
        static const int dy[4] = {0, 0, 1, -1};

        for (int z = 0; z < 10; ++z) {
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (type[x][y][z] == EMPTY) {
                        cur_dist[x][y] = 99;
                    } else if (z == 0 || is_on_core_top(x, y, z)) {
                        cur_dist[x][y] = 0;
                    } else {
                        cur_dist[x][y] = prev_dist[x][y]; // <= 2 if z-1 stood, 99 if z-1 empty
                    }
                }
            }
            // Pass 1: propagate 0 -> 1
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (cur_dist[x][y] == 0) {
                        for (int d = 0; d < 4; ++d) {
                            int nx = x + dx[d], ny = y + dy[d];
                            if ((unsigned)nx < 24u && (unsigned)ny < 24u && type[nx][ny][z] != EMPTY) {
                                if (cur_dist[nx][ny] > 1) cur_dist[nx][ny] = 1;
                            }
                        }
                    }
                }
            }
            // Pass 2: propagate 1 -> 2
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (cur_dist[x][y] == 1) {
                        for (int d = 0; d < 4; ++d) {
                            int nx = x + dx[d], ny = y + dy[d];
                            if ((unsigned)nx < 24u && (unsigned)ny < 24u && type[nx][ny][z] != EMPTY) {
                                if (cur_dist[nx][ny] > 2) cur_dist[nx][ny] = 2;
                            }
                        }
                    }
                }
            }
            // Remove unsupported blocks at layer z
            for (int x = 0; x < 24; ++x) {
                for (int y = 0; y < 24; ++y) {
                    if (type[x][y][z] != EMPTY && cur_dist[x][y] > 2) {
                        type[x][y][z] = EMPTY;
                        hp[x][y][z] = 0;
                        cur_dist[x][y] = 99;
                        removed++;
                    }
                }
            }
            memcpy(prev_dist, cur_dist, sizeof(cur_dist));
        }
        collapsed_blocks += removed;
        return removed;
    }

    bool validate(const std::vector<BlockSpec>& specs, std::string& err, int& total_cost) {
        memset(type, 0, sizeof(type));
        memset(hp, 0, sizeof(hp));
        total_cost = 0;
        for (size_t i = 0; i < specs.size(); ++i) {
            const auto& b = specs[i];
            if (b.x < 0 || b.x >= 24 || b.y < 0 || b.y >= 24 || b.z < 0 || b.z >= 10) {
                err = "Block outside grid";
                return false;
            }
            if (is_core(b.x, b.y, b.z)) {
                err = "Block inside core";
                return false;
            }
            if (b.z == 0 && b.x >= 9 && b.x <= 14 && b.y >= 9 && b.y <= 14) {
                err = "Block in clear ground zone around core";
                return false;
            }
            if (b.type != WOOD && b.type != STONE && b.type != IRON) {
                err = "Unknown block type";
                return false;
            }
            if (type[b.x][b.y][b.z] != EMPTY) {
                err = "Duplicate block cell";
                return false;
            }
            type[b.x][b.y][b.z] = b.type;
            hp[b.x][b.y][b.z] = block_max_hp(b.type);
            total_cost += block_cost(b.type);
        }
        if (total_cost > 1000) {
            err = "Over budget: " + std::to_string(total_cost);
            return false;
        }
        int unsup = enforce_support();
        if (unsup > 0) {
            err = "Unsupported blocks: " + std::to_string(unsup);
            return false;
        }
        return true;
    }

    struct Cell { int x, y, z; };

    static void sample_edge(std::mt19937_64& rng, double& x0, double& y0) {
        std::uniform_int_distribution<int> edge_dist(0, 3);
        std::uniform_real_distribution<double> pos_dist(0.5, 23.5);
        int e = edge_dist(rng);
        double p = pos_dist(rng);
        if (e == 0) { x0 = 0.0; y0 = p; }
        else if (e == 1) { x0 = 24.0; y0 = p; }
        else if (e == 2) { x0 = p; y0 = 0.0; }
        else { x0 = p; y0 = 24.0; }
    }

    static int trace_parabola(double x0, double y0, double xt, double yt, double h_mid, Cell* out_cells) {
        // Z(u) = a u^2 + b u + 0.5
        double a = 3.0 - 4.0 * h_mid;
        double b = 4.0 * h_mid - 2.5;
        double c = 0.5;
        // Find u_end > 0 where Z(u) = 0
        double disc = b * b - 4.0 * a * c;
        double u_end = (-b - std::sqrt(disc)) / (2.0 * a); // a < 0, so -sqrt / (2a) is the positive root

        double dx = xt - x0;
        double dy = yt - y0;

        // Also clamp u_end if X(u) or Y(u) leaves [0, 24] for u > 0
        if (dx > 1e-12) {
            double ux = (24.0 - x0) / dx;
            if (ux >= 0.0 && ux < u_end) u_end = ux;
        } else if (dx < -1e-12) {
            double ux = (0.0 - x0) / dx;
            if (ux >= 0.0 && ux < u_end) u_end = ux;
        }
        if (dy > 1e-12) {
            double uy = (24.0 - y0) / dy;
            if (uy >= 0.0 && uy < u_end) u_end = uy;
        } else if (dy < -1e-12) {
            double uy = (0.0 - y0) / dy;
            if (uy >= 0.0 && uy < u_end) u_end = uy;
        }

        double us[96];
        int nu = 0;
        us[nu++] = 0.0;
        us[nu++] = u_end;

        if (std::abs(dx) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(x0, x0 + dx * u_end)));
            int kmax = std::min(23, (int)std::floor(std::max(x0, x0 + dx * u_end)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - x0) / dx;
                if (u > 1e-12 && u < u_end - 1e-12) us[nu++] = u;
            }
        }
        if (std::abs(dy) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(y0, y0 + dy * u_end)));
            int kmax = std::min(23, (int)std::floor(std::max(y0, y0 + dy * u_end)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - y0) / dy;
                if (u > 1e-12 && u < u_end - 1e-12) us[nu++] = u;
            }
        }
        for (int kz = 1; kz <= 10; ++kz) {
            double d = b * b - 4.0 * a * (c - kz);
            if (d > 0.0) {
                double sd = std::sqrt(d);
                double u1 = (-b + sd) / (2.0 * a);
                double u2 = (-b - sd) / (2.0 * a);
                if (u1 > 1e-12 && u1 < u_end - 1e-12) us[nu++] = u1;
                if (u2 > 1e-12 && u2 < u_end - 1e-12) us[nu++] = u2;
            }
        }

        std::sort(us, us + nu);

        int ncells = 0;
        for (int i = 0; i + 1 < nu; ++i) {
            if (us[i + 1] - us[i] < 1e-11) continue;
            double um = 0.5 * (us[i] + us[i + 1]);
            double X = x0 + dx * um;
            double Y = y0 + dy * um;
            double Z = (a * um + b) * um + c;
            int cx = (int)std::floor(X);
            int cy = (int)std::floor(Y);
            int cz = (int)std::floor(Z);
            if (cx < 0 || cx >= 24 || cy < 0 || cy >= 24 || cz < 0) continue;
            if (cz >= 10) continue; // above grid, flies freely
            if (ncells > 0 && out_cells[ncells - 1].x == cx && out_cells[ncells - 1].y == cy && out_cells[ncells - 1].z == cz) {
                continue;
            }
            out_cells[ncells++] = {cx, cy, cz};
        }
        return ncells;
    }

    static int trace_ram(double x0, double y0, double xt, double yt, Cell* out_cells) {
        // Straight line from (x0, y0) to (xt, yt) at z = 0.
        // Note: xt, yt in [11.1, 12.9], which is inside the core [11, 13]^2, where ram stops!
        double dx = xt - x0;
        double dy = yt - y0;
        double us[64];
        int nu = 0;
        us[nu++] = 0.0;
        us[nu++] = 1.0;
        if (std::abs(dx) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(x0, xt)));
            int kmax = std::min(23, (int)std::floor(std::max(x0, xt)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - x0) / dx;
                if (u > 1e-12 && u < 1.0 - 1e-12) us[nu++] = u;
            }
        }
        if (std::abs(dy) > 1e-12) {
            int kmin = std::max(1, (int)std::ceil(std::min(y0, yt)));
            int kmax = std::min(23, (int)std::floor(std::max(y0, yt)));
            for (int k = kmin; k <= kmax; ++k) {
                double u = (k - y0) / dy;
                if (u > 1e-12 && u < 1.0 - 1e-12) us[nu++] = u;
            }
        }
        std::sort(us, us + nu);
        int ncells = 0;
        for (int i = 0; i + 1 < nu; ++i) {
            if (us[i + 1] - us[i] < 1e-11) continue;
            double um = 0.5 * (us[i] + us[i + 1]);
            int cx = (int)std::floor(x0 + dx * um);
            int cy = (int)std::floor(y0 + dy * um);
            if (cx < 0 || cx >= 24 || cy < 0 || cy >= 24) continue;
            if (ncells > 0 && out_cells[ncells - 1].x == cx && out_cells[ncells - 1].y == cy) continue;
            out_cells[ncells++] = {cx, cy, 0};
        }
        return ncells;
    }

    void fire_spread(int sx, int sy, int sz) {
        // Order: up, +x, -x, +y, -y, down
        static const int fdx[6] = {0, 1, -1, 0, 0, 0};
        static const int fdy[6] = {0, 0, 0, 1, -1, 0};
        static const int fdz[6] = {1, 0, 0, 0, 0, -1};

        Cell q[8];
        int head = 0, tail = 0;
        q[tail++] = {sx, sy, sz};
        type[sx][sy][sz] = EMPTY;
        hp[sx][sy][sz] = 0;

        while (head < tail) {
            Cell c = q[head++];
            if (tail == 8) break;
            for (int d = 0; d < 6; ++d) {
                int nx = c.x + fdx[d];
                int ny = c.y + fdy[d];
                int nz = c.z + fdz[d];
                if ((unsigned)nx < 24u && (unsigned)ny < 24u && (unsigned)nz < 10u) {
                    if (type[nx][ny][nz] == WOOD) {
                        type[nx][ny][nz] = EMPTY;
                        hp[nx][ny][nz] = 0;
                        q[tail++] = {nx, ny, nz};
                        if (tail == 8) break;
                    }
                }
            }
        }
        burned_blocks += tail;
        enforce_support();
    }

    int run_siege(const std::vector<BlockSpec>& specs, int initial_cost, std::mt19937_64& rng) {
        memset(type, 0, sizeof(type));
        memset(hp, 0, sizeof(hp));
        for (const auto& b : specs) {
            type[b.x][b.y][b.z] = b.type;
            hp[b.x][b.y][b.z] = block_max_hp(b.type);
        }

        int coins = 1000 - initial_cost;
        int core_hp = 100;

        std::uniform_real_distribution<double> hmid_dist(3.0, 9.0);
        std::normal_distribution<double> b_err(0.0, 1.6);
        std::normal_distribution<double> f_err(0.0, 2.4);
        std::uniform_real_distribution<double> ram_t(11.1, 12.9);

        Cell path[96];
        std::vector<int> shots; // 0 = boulder, 1 = firepot
        shots.reserve(96);

        for (int wave = 1; wave <= 40; ++wave) {
            int nb = 4 + wave;
            int nf = (wave % 2 == 0) ? wave : 0;
            shots.clear();
            shots.insert(shots.end(), nb, 0);
            shots.insert(shots.end(), nf, 1);
            std::shuffle(shots.begin(), shots.end(), rng);

            int b_dmg_base = 60 + 6 * wave;

            for (int st : shots) {
                double x0, y0;
                sample_edge(rng, x0, y0);
                double h_mid = hmid_dist(rng);
                if (st == 0) {
                    double xt = 12.0 + b_err(rng);
                    double yt = 12.0 + b_err(rng);
                    int nc = trace_parabola(x0, y0, xt, yt, h_mid, path);
                    int dmg = b_dmg_base;
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y, cz = path[i].z;
                        if (is_core(cx, cy, cz)) {
                            core_hp -= dmg;
                            boulder_core_dmg += dmg;
                            break;
                        }
                        if (type[cx][cy][cz] != EMPTY) {
                            if (hp[cx][cy][cz] > dmg) {
                                hp[cx][cy][cz] -= dmg;
                                break;
                            } else {
                                dmg -= hp[cx][cy][cz];
                                type[cx][cy][cz] = EMPTY;
                                hp[cx][cy][cz] = 0;
                                enforce_support();
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) {
                        death_by_boulder++;
                        coins_left_at_death += coins;
                        return wave - 1;
                    }
                } else {
                    double xt = 12.0 + f_err(rng);
                    double yt = 12.0 + f_err(rng);
                    int nc = trace_parabola(x0, y0, xt, yt, h_mid, path);
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y, cz = path[i].z;
                        if (is_core(cx, cy, cz)) {
                            break; // does nothing to core
                        }
                        if (type[cx][cy][cz] != EMPTY) {
                            if (type[cx][cy][cz] == WOOD) {
                                fire_spread(cx, cy, cz);
                            }
                            break; // only matters if FIRST block on path is wood
                        }
                    }
                }
            }

            // Rams
            if (wave % 3 == 0) {
                int r_dmg_base = 200 + 20 * wave;
                for (int r = 0; r < 2; ++r) {
                    double x0, y0;
                    sample_edge(rng, x0, y0);
                    double xt = ram_t(rng);
                    double yt = ram_t(rng);
                    int nc = trace_ram(x0, y0, xt, yt, path);
                    int dmg = r_dmg_base;
                    for (int i = 0; i < nc; ++i) {
                        int cx = path[i].x, cy = path[i].y;
                        if (is_core(cx, cy, 0)) {
                            core_hp -= dmg;
                            ram_core_dmg += dmg;
                            break;
                        }
                        if (type[cx][cy][0] != EMPTY) {
                            if (hp[cx][cy][0] > dmg) {
                                hp[cx][cy][0] -= dmg;
                                break;
                            } else {
                                dmg -= hp[cx][cy][0];
                                type[cx][cy][0] = EMPTY;
                                hp[cx][cy][0] = 0;
                                enforce_support();
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) {
                        death_by_ram++;
                        coins_left_at_death += coins;
                        return wave - 1;
                    }
                }
            }

            // Repair after wave
            for (const auto& b : specs) {
                if (type[b.x][b.y][b.z] == EMPTY) {
                    int c = block_cost(b.type);
                    if (coins >= c) {
                        bool supported_below = (b.z == 0) ||
                                               is_on_core_top(b.x, b.y, b.z) ||
                                               (type[b.x][b.y][b.z - 1] != EMPTY);
                        if (supported_below) {
                            coins -= c;
                            type[b.x][b.y][b.z] = b.type;
                            hp[b.x][b.y][b.z] = block_max_hp(b.type);
                        }
                    }
                }
            }
        }
        return 40;
    }
};

// Minimal JSON parser for {"blocks": [{"x": 0, "y": 0, "z": 0, "type": "stone"}, ...]}
bool load_fort_json(const std::string& filename, std::vector<BlockSpec>& specs, std::string& err) {
    std::ifstream f(filename);
    if (!f) { err = "Cannot open " + filename; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();

    size_t pos = s.find("\"blocks\"");
    if (pos == std::string::npos) { err = "No 'blocks' key"; return false; }
    pos = s.find('[', pos);
    if (pos == std::string::npos) { err = "No '['"; return false; }

    while (true) {
        size_t ob = s.find('{', pos);
        size_t cb_arr = s.find(']', pos);
        if (ob == std::string::npos || (cb_arr != std::string::npos && cb_arr < ob)) break;
        size_t cb = s.find('}', ob);
        if (cb == std::string::npos) { err = "Unclosed '{'"; return false; }
        std::string obj = s.substr(ob, cb - ob + 1);

        auto get_int = [&](const char* key, int& out) -> bool {
            std::string k = std::string("\"") + key + "\"";
            size_t kp = obj.find(k);
            if (kp == std::string::npos) return false;
            kp = obj.find(':', kp);
            if (kp == std::string::npos) return false;
            kp++;
            while (kp < obj.size() && (obj[kp] == ' ' || obj[kp] == '\t' || obj[kp] == '\n')) kp++;
            char* endp = nullptr;
            out = (int)std::strtol(obj.c_str() + kp, &endp, 10);
            return endp != obj.c_str() + kp;
        };

        BlockSpec b;
        if (!get_int("x", b.x) || !get_int("y", b.y) || !get_int("z", b.z)) {
            err = "Missing x/y/z in " + obj;
            return false;
        }
        if (obj.find("\"wood\"") != std::string::npos) b.type = WOOD;
        else if (obj.find("\"stone\"") != std::string::npos) b.type = STONE;
        else if (obj.find("\"iron\"") != std::string::npos) b.type = IRON;
        else { err = "Unknown type in " + obj; return false; }

        specs.push_back(b);
        pos = cb + 1;
    }
    return true;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: ./sim fort.json [num_sieges=2000] [seed=42]\n";
        return 1;
    }
    std::string fname = argv[1];
    int num_sieges = (argc >= 3) ? std::atoi(argv[2]) : 2000;
    uint64_t seed = (argc >= 4) ? std::strtoull(argv[3], nullptr, 10) : 42ULL;

    std::vector<BlockSpec> specs;
    std::string err;
    if (!load_fort_json(fname, specs, err)) {
        std::cerr << "JSON Error: " << err << "\n";
        return 1;
    }

    Simulator sim;
    int cost = 0;
    if (!sim.validate(specs, err, cost)) {
        std::cerr << "INVALID: " << err << "\n";
        return 1;
    }

    std::mt19937_64 rng(seed);
    double sum = 0.0, sum2 = 0.0;
    int min_s = 100, max_s = 0;
    for (int i = 0; i < num_sieges; ++i) {
        int s = sim.run_siege(specs, cost, rng);
        sum += s;
        sum2 += (double)s * s;
        if (s < min_s) min_s = s;
        if (s > max_s) max_s = s;
    }
    double mean = sum / num_sieges;
    double var = (sum2 / num_sieges) - mean * mean;
    double se = std::sqrt(std::max(0.0, var) / num_sieges);

    std::printf("VALID | blocks=%zu cost=%d repair_bank=%d\n", specs.size(), cost, 1000 - cost);
    std::printf("Mean=%.4f +- %.4f (min=%d, max=%d, N=%d)\n", mean, se, min_s, max_s, num_sieges);
    std::printf("Deaths: boulder=%.1f%% ram=%.1f%% | avg_coins_left_at_death=%.1f\n",
                100.0 * sim.death_by_boulder / num_sieges,
                100.0 * sim.death_by_ram / num_sieges,
                (sim.death_by_boulder + sim.death_by_ram) ? (double)sim.coins_left_at_death / (sim.death_by_boulder + sim.death_by_ram) : 0.0);
    std::printf("Per siege: collapsed=%.2f burned=%.2f core_dmg(boulder=%.1f, ram=%.1f)\n",
                (double)sim.collapsed_blocks / num_sieges,
                (double)sim.burned_blocks / num_sieges,
                (double)sim.boulder_core_dmg / num_sieges,
                (double)sim.ram_core_dmg / num_sieges);
    return 0;
}
