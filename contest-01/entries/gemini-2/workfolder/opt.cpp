#include "sim.cpp"
#include <cstdio>
#include <thread>
#include <mutex>
#include <chrono>
#include <atomic>

struct OrbitCell {
    int x, y, z, par;
};

struct OrbitInfo {
    int ox, oy, z;
    int cheb_r;
    int dist_sq;
    std::vector<OrbitCell> cells;
};

static std::vector<OrbitInfo> g_orbits;
static int g_orbit_lookup[24][24][10];

static void init_orbits() {
    std::memset(g_orbit_lookup, -1, sizeof(g_orbit_lookup));
    for (int z = 0; z <= 7; ++z) {
        int max_ox = (z == 0) ? 22 : 17; // r<=11 at z=0, r<=6 at z>=1
        for (int ox = 12; ox <= max_ox; ++ox) {
            for (int oy = 12; oy <= ox; ++oy) {
                if (z <= 1 && ox == 12 && oy == 12) continue; // core
                int id = (int)g_orbits.size();
                OrbitInfo oi;
                oi.ox = ox;
                oi.oy = oy;
                oi.z = z;
                oi.cheb_r = ox - 11;
                oi.dist_sq = (2 * ox - 23) * (2 * ox - 23) + (2 * oy - 23) * (2 * oy - 23);
                g_orbits.push_back(oi);
            }
        }
    }
    for (int x = 0; x < 24; ++x) {
        for (int y = 0; y < 24; ++y) {
            int ax = (x < 12) ? (23 - x) : x;
            int ay = (y < 12) ? (23 - y) : y;
            if (ay > ax) std::swap(ax, ay);
            for (int z = 0; z <= 7; ++z) {
                for (size_t k = 0; k < g_orbits.size(); ++k) {
                    if (g_orbits[k].ox == ax && g_orbits[k].oy == ay && g_orbits[k].z == z) {
                        g_orbit_lookup[x][y][z] = (int)k;
                        g_orbits[k].cells.push_back({x, y, z, (x + y + z) & 1});
                        break;
                    }
                }
            }
        }
    }
}

struct Genome {
    std::vector<uint8_t> state; // 0..9
    std::vector<uint8_t> prio;  // 0..5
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
        case 0: return 0;
        case 1: return 1;
        case 2: return 2;
        case 3: return 3;
        case 4: return (par == 0) ? 1 : 0;
        case 5: return (par == 1) ? 1 : 0;
        case 6: return (par == 0) ? 2 : 1;
        case 7: return (par == 1) ? 2 : 1;
        case 8: return (par == 0) ? 2 : 0;
        case 9: return (par == 1) ? 2 : 0;
        default: return 0;
    }
}

static int genome_to_blocks(const Genome& g, int* xs, int* ys, int* zs, int* ts, int& out_cost) {
    BlockItem items[1024];
    int cnt = 0;
    int cost = 0;
    const int nb = (int)g_orbits.size();
    for (int k = 0; k < nb; ++k) {
        uint8_t st = g.state[k];
        if (st == 0) continue;
        int pr = g.prio[k];
        int dsq = g_orbits[k].dist_sq;
        for (const auto& c : g_orbits[k].cells) {
            int t = decode_cell_type(st, c.par);
            if (t == 0) continue;
            cost += BLOCK_COST[t];
            if (cost > 1000 || cnt >= 1000) {
                out_cost = cost;
                return -1;
            }
            items[cnt++] = {pr, dsq, c.z, c.x, c.y, t};
        }
    }
    out_cost = cost;
    std::sort(items, items + cnt);
    for (int i = 0; i < cnt; ++i) {
        xs[i] = items[i].x;
        ys[i] = items[i].y;
        zs[i] = items[i].z;
        ts[i] = items[i].type;
    }
    return cnt;
}

static double eval_genome(void* ds, const Genome& g) {
    int xs[1024], ys[1024], zs[1024], ts[1024];
    int cost = 0;
    int n = genome_to_blocks(g, xs, ys, zs, ts, cost);
    if (n < 0) return -1.0;
    return evaluate_fort(ds, n, xs, ys, zs, ts, nullptr);
}

static Genome make_seed_genome(int variant) {
    int nb = (int)g_orbits.size();
    Genome g;
    g.state.assign(nb, 0);
    g.prio.assign(nb, 2);

    for (int k = 0; k < nb; ++k) {
        const auto& oi = g_orbits[k];
        double r = std::sqrt(oi.dist_sq) * 0.5;
        double dz = std::max(0.0, oi.z - 0.8);

        if (variant % 5 == 0) {
            // v2-like seed
            if (oi.z == 0 && oi.cheb_r <= 7) {
                g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            }
            if ((r / 3.3)*(r / 3.3) + (dz / 4.0)*(dz / 4.0) <= 1.0) {
                if ((oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) || (oi.z == 2 && oi.cheb_r == 1))
                    g.state[k] = 3;
                else
                    g.state[k] = 2;
            }
        } else if (variant % 5 == 1) {
            // Ultra-compact composite wood+stone dome + huge repair bank!
            if (oi.z == 0 && oi.cheb_r <= 8) {
                g.state[k] = (oi.cheb_r <= 3) ? 2 : 4;
            }
            if ((r / 2.8)*(r / 2.8) + (dz / 3.6)*(dz / 3.6) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else if (r <= 2.0 && oi.z <= 2) g.state[k] = 6; // stone/wood composite inside!
                else g.state[k] = 2;
            }
        } else if (variant % 5 == 2) {
            // Tight stone + wood ram field
            if (oi.z == 0 && oi.cheb_r <= 10) {
                if (oi.cheb_r == 2) g.state[k] = 3;
                else if (oi.cheb_r == 3) g.state[k] = 2;
                else g.state[k] = 4;
            }
            if ((r / 2.6)*(r / 2.6) + (dz / 3.5)*(dz / 3.5) <= 1.0 && oi.z >= 1) {
                g.state[k] = 2;
            }
        } else if (variant % 5 == 3) {
            // Composite 3D checkerboard dome with stone outer skin
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = 4;
            if ((r / 3.4)*(r / 3.4) + (dz / 4.0)*(dz / 4.0) <= 1.0) {
                if ((r / 2.5)*(r / 2.5) + (dz / 3.0)*(dz / 3.0) <= 1.0) g.state[k] = 6;
                else g.state[k] = 2;
            }
        } else {
            // Minimal high-repair-bank shell (r<=2, z<=3)
            if (oi.cheb_r <= 2 && oi.z <= 3) g.state[k] = 2;
            if (oi.z == 0 && oi.cheb_r <= 6) g.state[k] = (oi.cheb_r <= 3) ? 2 : 4;
        }
    }
    return g;
}

static void save_genome_json(const Genome& g, const char* filename) {
    int xs[1024], ys[1024], zs[1024], ts[1024];
    int cost = 0;
    int n = genome_to_blocks(g, xs, ys, zs, ts, cost);
    FILE* f = fopen(filename, "w");
    fprintf(f, "{\"blocks\": [");
    const char* tnames[4] = {"", "wood", "stone", "iron"};
    for (int i = 0; i < n; ++i) {
        fprintf(f, "%s{\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%s\"}",
                (i == 0 ? "" : ", "), xs[i], ys[i], zs[i], tnames[ts[i]]);
    }
    fprintf(f, "]}\n");
    fclose(f);
}

int main() {
    init_orbits();
    int nb = (int)g_orbits.size();
    printf("Initialized %d active symmetry orbits.\n", nb);

    auto t_start = std::chrono::steady_clock::now();
    void* ds_train = create_dataset(300, 20261219);
    void* ds_val   = create_dataset(1500, 987654321);

    // Weighted orbit sampling: inner orbits sampled 3x more often
    std::vector<int> weighted_orbits;
    for (int k = 0; k < nb; ++k) {
        int w = (g_orbits[k].cheb_r <= 3) ? 4 : (g_orbits[k].cheb_r <= 5 ? 2 : 1);
        for (int i = 0; i < w; ++i) weighted_orbits.push_back(k);
    }

    const int NUM_THREADS = 10;
    std::vector<Genome> thread_best(NUM_THREADS);
    std::vector<double> thread_best_sc(NUM_THREADS, -1.0);
    std::atomic<long long> total_evals{0};

    auto worker = [&](int tid) {
        std::mt19937_64 rng(1337 + tid * 99991);
        Genome cur = make_seed_genome(tid);
        double cur_sc = eval_genome(ds_train, cur);
        if (cur_sc < 0) {
            cur = make_seed_genome(0);
            cur_sc = eval_genome(ds_train, cur);
        }
        Genome best = cur;
        double best_sc = cur_sc;

        std::uniform_real_distribution<double> u01(0.0, 1.0);
        std::uniform_int_distribution<int> orb_pick(0, (int)weighted_orbits.size() - 1);
        std::uniform_int_distribution<int> st_pick(0, 9);
        std::uniform_int_distribution<int> pr_pick(0, 5);

        int iter = 0;
        while (true) {
            if ((iter & 63) == 0) {
                double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
                if (elapsed > 38.0) break;
            }
            ++iter;
            double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            double progress = std::min(1.0, elapsed / 38.0);
            double temp = 0.20 * std::pow(0.005 / 0.20, progress);

            Genome cand = cur;
            double r = u01(rng);
            if (r < 0.65) {
                int k = weighted_orbits[orb_pick(rng)];
                uint8_t ns = (uint8_t)st_pick(rng);
                if (ns == cand.state[k]) ns = 0;
                cand.state[k] = ns;
            } else if (r < 0.82) {
                // Mutate two orbits at once (e.g. trade outer for inner or vertical pair)
                int k1 = weighted_orbits[orb_pick(rng)];
                int k2 = weighted_orbits[orb_pick(rng)];
                cand.state[k1] = (uint8_t)st_pick(rng);
                cand.state[k2] = (uint8_t)st_pick(rng);
            } else {
                // Mutate priority of 1 or 2 non-empty orbits
                int k = weighted_orbits[orb_pick(rng)];
                cand.prio[k] = (uint8_t)pr_pick(rng);
                int k2 = weighted_orbits[orb_pick(rng)];
                cand.prio[k2] = (uint8_t)pr_pick(rng);
            }

            double sc = eval_genome(ds_train, cand);
            total_evals.fetch_add(1, std::memory_order_relaxed);
            if (sc < 0.0) continue; // invalid support or cost > 1000

            double diff = sc - cur_sc;
            if (diff >= 0.0 || u01(rng) < std::exp(diff / temp)) {
                cur = std::move(cand);
                cur_sc = sc;
                if (sc > best_sc) {
                    best = cur;
                    best_sc = sc;
                }
            }

            // Periodic restart to thread best if drifted too far at low temp
            if ((iter % 800) == 0 && cur_sc < best_sc - 0.25) {
                cur = best;
                cur_sc = best_sc;
            }
        }
        thread_best[tid] = best;
        thread_best_sc[tid] = best_sc;
    };

    std::vector<std::thread> threads;
    for (int t = 0; t < NUM_THREADS; ++t) threads.emplace_back(worker, t);
    for (auto& th : threads) th.join();

    printf("Stage 1 finished: %lld evaluations.\n", (long long)total_evals.load());

    int best_tid = 0;
    double best_val = -1.0;
    for (int t = 0; t < NUM_THREADS; ++t) {
        int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
        int n = genome_to_blocks(thread_best[t], xs, ys, zs, ts, cost);
        double vsc = evaluate_fort(ds_val, n, xs, ys, zs, ts, nullptr);
        printf("  Thread %d: train=%.3f | val(1500)=%.3f | cost=%d (rep=%d) | blocks=%d\n",
               t, thread_best_sc[t], vsc, cost, 1000 - cost, n);
        if (vsc > best_val) {
            best_val = vsc;
            best_tid = t;
        }
    }

    // Stage 2: Parallel Greedy Coordinate Descent polishing on ds_val (1500 sieges!)
    Genome champ = thread_best[best_tid];
    double champ_sc = best_val;
    printf("Starting Stage 2 coordinate polishing on 1500 sieges from %.3f...\n", champ_sc);

    for (int pass = 0; pass < 3; ++pass) {
        bool improved = false;
        for (int k = 0; k < nb; ++k) {
            double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (elapsed > 68.0) break;

            // Test all 10 states + priority tweaks for orbit k in parallel across 10 threads!
            double cand_scores[16];
            Genome cands[16];
            int nc = 0;
            for (int st = 0; st < 10; ++st) {
                if (st == champ.state[k]) continue;
                cands[nc] = champ;
                cands[nc].state[k] = (uint8_t)st;
                nc++;
            }
            if (champ.state[k] != 0) {
                for (int pr = 0; pr < 6; ++pr) {
                    if (pr == champ.prio[k]) continue;
                    cands[nc] = champ;
                    cands[nc].prio[k] = (uint8_t)pr;
                    nc++;
                }
            }

            std::vector<std::thread> pthreads;
            for (int t = 0; t < NUM_THREADS; ++t) {
                pthreads.emplace_back([&, t]() {
                    for (int idx = t; idx < nc; idx += NUM_THREADS) {
                        cand_scores[idx] = eval_genome(ds_val, cands[idx]);
                    }
                });
            }
            for (auto& th : pthreads) th.join();

            int win_idx = -1;
            double win_sc = champ_sc;
            for (int idx = 0; idx < nc; ++idx) {
                if (cand_scores[idx] > win_sc + 1e-6) {
                    win_sc = cand_scores[idx];
                    win_idx = idx;
                }
            }
            if (win_idx >= 0) {
                champ = cands[win_idx];
                champ_sc = win_sc;
                improved = true;
            }
        }
        printf("  Pass %d champ val(1500) = %.3f\n", pass + 1, champ_sc);
        if (!improved) break;
    }

    // Independent final test on 3000 unseen sieges!
    void* ds_test = create_dataset(3000, 555666777);
    int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
    int n = genome_to_blocks(champ, xs, ys, zs, ts, cost);
    double test_sc = evaluate_fort(ds_test, n, xs, ys, zs, ts, nullptr);
    printf("FINAL CHAMP: unseen(3000)=%.3f | cost=%d (repair=%d) | blocks=%d\n",
           test_sc, cost, 1000 - cost, n);

    save_genome_json(champ, "fort_opt.json");
    free_dataset(ds_train);
    free_dataset(ds_val);
    free_dataset(ds_test);
    return 0;
}
