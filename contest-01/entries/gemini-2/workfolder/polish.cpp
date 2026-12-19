#include "sim.cpp"
#include <cstdio>
#include <thread>
#include <chrono>

struct OrbitCell { int x, y, z, par; };
struct OrbitInfo {
    int ox, oy, z, col_id, cheb_r, dist_sq;
    std::vector<OrbitCell> cells;
};

static std::vector<OrbitInfo> g_orbits;
static int g_num_cols = 0;
static int g_col_map[24][24];
static int g_orb_lookup[24][24][10];

static void init_orbits() {
    std::memset(g_col_map, -1, sizeof(g_col_map));
    std::memset(g_orb_lookup, -1, sizeof(g_orb_lookup));
    for (int ox = 12; ox <= 22; ++ox)
        for (int oy = 12; oy <= ox; ++oy)
            g_col_map[ox][oy] = g_num_cols++;
    for (int z = 0; z <= 7; ++z) {
        int max_ox = (z == 0) ? 22 : 17;
        for (int ox = 12; ox <= max_ox; ++ox) {
            for (int oy = 12; oy <= ox; ++oy) {
                if (z <= 1 && ox == 12 && oy == 12) continue;
                OrbitInfo oi;
                oi.ox = ox; oi.oy = oy; oi.z = z;
                oi.col_id = g_col_map[ox][oy];
                oi.cheb_r = ox - 11;
                oi.dist_sq = (2 * ox - 23) * (2 * ox - 23) + (2 * oy - 23) * (2 * oy - 23);
                g_orbits.push_back(oi);
            }
        }
    }
    for (int x = 0; x < 24; ++x)
        for (int y = 0; y < 24; ++y) {
            int ax = (x < 12) ? (23 - x) : x;
            int ay = (y < 12) ? (23 - y) : y;
            if (ay > ax) std::swap(ax, ay);
            for (int z = 0; z <= 7; ++z)
                for (size_t k = 0; k < g_orbits.size(); ++k)
                    if (g_orbits[k].ox == ax && g_orbits[k].oy == ay && g_orbits[k].z == z) {
                        g_orb_lookup[x][y][z] = (int)k;
                        g_orbits[k].cells.push_back({x, y, z, (x + y + z) & 1});
                        break;
                    }
        }
}

struct Genome {
    std::vector<uint8_t> state;
    std::vector<uint8_t> col_prio;
};

struct BlockItem {
    int prio, dist_sq, z, x, y, type;
    bool operator<(const BlockItem& o) const {
        if (prio != o.prio) return prio < o.prio;
        if (dist_sq != o.dist_sq) return dist_sq < o.dist_sq;
        if (z != o.z) return z < o.z;
        if (x != o.x) return x < o.x;
        return y < o.y;
    }
};

static inline int decode_cell_type(uint8_t st, int par) {
    switch (st) {
        case 0: return 0; case 1: return 1; case 2: return 2; case 3: return 3;
        case 4: return (par == 0) ? 1 : 0; case 5: return (par == 1) ? 1 : 0;
        case 6: return (par == 0) ? 2 : 1; case 7: return (par == 1) ? 2 : 1;
        case 8: return (par == 0) ? 2 : 0; case 9: return (par == 1) ? 2 : 0;
        default: return 0;
    }
}

static int genome_to_blocks(const Genome& g, int* xs, int* ys, int* zs, int* ts, int& out_cost) {
    BlockItem items[1024];
    int cnt = 0, cost = 0;
    for (int k = 0; k < (int)g_orbits.size(); ++k) {
        uint8_t st = g.state[k];
        if (st == 0) continue;
        int pr = g.col_prio[g_orbits[k].col_id];
        int dsq = g_orbits[k].dist_sq;
        for (const auto& c : g_orbits[k].cells) {
            int t = decode_cell_type(st, c.par);
            if (!t) continue;
            cost += BLOCK_COST[t];
            if (cost > 1000 || cnt >= 1000) { out_cost = cost; return -1; }
            items[cnt++] = {pr, dsq, c.z, c.x, c.y, t};
        }
    }
    out_cost = cost;
    std::sort(items, items + cnt);
    for (int i = 0; i < cnt; ++i) {
        xs[i] = items[i].x; ys[i] = items[i].y; zs[i] = items[i].z; ts[i] = items[i].type;
    }
    return cnt;
}

static double eval_genome(void* ds, const Genome& g) {
    int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
    int n = genome_to_blocks(g, xs, ys, zs, ts, cost);
    return (n < 0) ? -1.0 : evaluate_fort(ds, n, xs, ys, zs, ts, nullptr);
}

int main() {
    init_orbits();
    int nb = (int)g_orbits.size();
    // Reconstruct genome from fort_opt2.json
    FILE* f = fopen("fort_opt2.json", "r");
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    std::string s(sz, '\0'); fread(&s[0], 1, sz, f); fclose(f);

    int grid_t[24][24][10] = {{{0}}};
    size_t pos = 0;
    int w_cnt = 0, s_cnt = 0, i_cnt = 0;
    while ((pos = s.find("\"x\":", pos)) != std::string::npos) {
        int x, y, z; char tbuf[16];
        sscanf(s.c_str() + pos, "\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%15[^\"]\"", &x, &y, &z, tbuf);
        int t = (tbuf[0] == 'w') ? 1 : (tbuf[0] == 's' ? 2 : 3);
        grid_t[x][y][z] = t;
        if (t == 1) w_cnt++; else if (t == 2) s_cnt++; else i_cnt++;
        pos += 4;
    }
    printf("Loaded fort_opt2.json: wood=%d, stone=%d, iron=%d\n", w_cnt, s_cnt, i_cnt);

    Genome champ;
    champ.state.assign(nb, 0);
    champ.col_prio.assign(g_num_cols, 2);
    for (int k = 0; k < nb; ++k) {
        int t0 = -1, t1 = -1;
        for (const auto& c : g_orbits[k].cells) {
            if (c.par == 0) t0 = grid_t[c.x][c.y][c.z];
            else t1 = grid_t[c.x][c.y][c.z];
        }
        if (t0 == -1) t0 = t1;
        if (t1 == -1) t1 = t0;
        for (int st = 0; st < 10; ++st) {
            if (decode_cell_type(st, 0) == t0 && decode_cell_type(st, 1) == t1) {
                champ.state[k] = st; break;
            }
        }
    }

    auto t_start = std::chrono::steady_clock::now();
    void* ds_opt  = create_dataset(1800, 314159265ULL);
    void* ds_test = create_dataset(3000, 555666777ULL);

    double champ_sc = eval_genome(ds_opt, champ);
    printf("Initial score on ds_opt(1800) = %.3f, unseen(3000) = %.3f\n", champ_sc, eval_genome(ds_test, champ));

    std::vector<int> order(nb);
    for (int k = 0; k < nb; ++k) order[k] = k;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (g_orbits[a].dist_sq != g_orbits[b].dist_sq) return g_orbits[a].dist_sq < g_orbits[b].dist_sq;
        return g_orbits[a].z < g_orbits[b].z;
    });

    for (int pass = 0; pass < 2; ++pass) {
        bool imp = false;
        for (int idx = 0; idx < nb; ++idx) {
            double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (el > 20.0) break;
            int k = order[idx];
            Genome cands[10]; double scs[10]; int nc = 0;
            for (int st = 0; st < 10; ++st) {
                if (st == champ.state[k]) continue;
                cands[nc] = champ; cands[nc].state[k] = (uint8_t)st; nc++;
            }
            std::vector<std::thread> ths;
            for (int t = 0; t < nc; ++t) ths.emplace_back([&, t]() { scs[t] = eval_genome(ds_opt, cands[t]); });
            for (auto& th : ths) th.join();
            int win = -1; double wsc = champ_sc;
            for (int c = 0; c < nc; ++c) if (scs[c] > wsc + 1e-6) { wsc = scs[c]; win = c; }
            if (win >= 0) { champ = cands[win]; champ_sc = wsc; imp = true; }
        }
        for (int col = 0; col < g_num_cols; ++col) {
            double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (el > 22.0) break;
            Genome cands[6]; double scs[6]; int nc = 0;
            for (int pr = 0; pr < 6; ++pr) {
                if (pr == champ.col_prio[col]) continue;
                cands[nc] = champ; cands[nc].col_prio[col] = (uint8_t)pr; nc++;
            }
            std::vector<std::thread> ths;
            for (int t = 0; t < nc; ++t) ths.emplace_back([&, t]() { scs[t] = eval_genome(ds_opt, cands[t]); });
            for (auto& th : ths) th.join();
            int win = -1; double wsc = champ_sc;
            for (int c = 0; c < nc; ++c) if (scs[c] > wsc + 1e-6) { wsc = scs[c]; win = c; }
            if (win >= 0) { champ = cands[win]; champ_sc = wsc; imp = true; }
        }
        printf("Pass %d: ds_opt(1800) = %.3f\n", pass + 1, champ_sc);
        if (!imp) break;
    }

    int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
    int n = genome_to_blocks(champ, xs, ys, zs, ts, cost);
    double test_sc = evaluate_fort(ds_test, n, xs, ys, zs, ts, nullptr);
    int nw=0, ns=0, ni=0;
    for (int i = 0; i < n; ++i) if (ts[i]==1) nw++; else if (ts[i]==2) ns++; else ni++;
    printf("POLISHED: unseen(3000)=%.3f | cost=%d (rep=%d) | blocks=%d (wood=%d, stone=%d, iron=%d)\n",
           test_sc, cost, 1000-cost, n, nw, ns, ni);

    if (test_sc > 11.626) {
        FILE* fo = fopen("fort_opt3.json", "w");
        fprintf(fo, "{\"blocks\": [");
        const char* tnames[4] = {"", "wood", "stone", "iron"};
        for (int i = 0; i < n; ++i)
            fprintf(fo, "%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",
                    (i == 0 ? "" : ", "), xs[i], ys[i], zs[i], tnames[ts[i]]);
        fprintf(fo, "]}\n");
        fclose(fo);
        printf("Saved improved fort_opt3.json!\n");
    }
    free_dataset(ds_opt);
    free_dataset(ds_test);
    return 0;
}
