#include "sim.cpp"
#include <cstdio>
#include <thread>
#include <chrono>
#include <atomic>

struct OrbitCell {
    int x, y, z, par;
};

struct OrbitInfo {
    int ox, oy, z;
    int col_id;
    int cheb_r;
    int dist_sq;
    std::vector<OrbitCell> cells;
};

static std::vector<OrbitInfo> g_orbits;
static int g_num_cols = 0;
static int g_col_map[24][24];

static void init_orbits() {
    std::memset(g_col_map, -1, sizeof(g_col_map));
    for (int ox = 12; ox <= 22; ++ox) {
        for (int oy = 12; oy <= ox; ++oy) {
            g_col_map[ox][oy] = g_num_cols++;
        }
    }
    for (int z = 0; z <= 7; ++z) {
        int max_ox = (z == 0) ? 22 : 17;
        for (int ox = 12; ox <= max_ox; ++ox) {
            for (int oy = 12; oy <= ox; ++oy) {
                if (z <= 1 && ox == 12 && oy == 12) continue;
                OrbitInfo oi;
                oi.ox = ox;
                oi.oy = oy;
                oi.z = z;
                oi.col_id = g_col_map[ox][oy];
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
                        g_orbits[k].cells.push_back({x, y, z, (x + y + z) & 1});
                        break;
                    }
                }
            }
        }
    }
}

struct Genome {
    std::vector<uint8_t> state;    // length g_orbits.size(), 0..9
    std::vector<uint8_t> col_prio; // length g_num_cols, 0..5 (guarantees bottom-up z within each column!)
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
        int pr = g.col_prio[g_orbits[k].col_id];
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

static Genome make_seed(int tid) {
    int nb = (int)g_orbits.size();
    Genome g;
    g.state.assign(nb, 0);
    g.col_prio.assign(g_num_cols, 2);

    for (int k = 0; k < nb; ++k) {
        const auto& oi = g_orbits[k];
        double r = std::sqrt(oi.dist_sq) * 0.5;
        double dz = std::max(0.0, oi.z - 0.8);

        if (tid == 0) {
            // v2 baseline
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            if ((r / 3.3)*(r / 3.3) + (dz / 4.0)*(dz / 4.0) <= 1.0) {
                if ((oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) || (oi.z == 2 && oi.cheb_r == 1)) g.state[k] = 3;
                else g.state[k] = 2;
            }
        } else if (tid == 1) {
            // Super-compact stone + iron core + huge repair bank (~450 cost, 550 repair!)
            if (oi.z == 0 && oi.cheb_r <= 6) g.state[k] = (oi.cheb_r <= 3) ? 2 : 4;
            if ((r / 2.6)*(r / 2.6) + (dz / 3.4)*(dz / 3.4) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else g.state[k] = 2;
            }
        } else if (tid == 2) {
            // Ultra-compact stone shell (no expensive iron on roof! stone roof = 26.7 HP/coin repair!)
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            if ((r / 2.9)*(r / 2.9) + (dz / 3.8)*(dz / 3.8) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else g.state[k] = 2;
            }
        } else if (tid == 3) {
            // Encased composite 3D stone/wood inside, stone skin, iron z=0 orthogonal!
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            if ((r / 3.3)*(r / 3.3) + (dz / 4.0)*(dz / 4.0) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else if ((r / 2.4)*(r / 2.4) + (dz / 2.8)*(dz / 2.8) <= 1.0) g.state[k] = 6;
                else g.state[k] = 2;
            }
        } else if (tid == 4) {
            // Overhanging sacrificial stone umbrella at z=3, r=3..4 (non-repairable!) + tight core
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            if (oi.cheb_r <= 2 && oi.z <= 3) {
                g.state[k] = (oi.z == 0 && oi.oy == 12) ? 3 : 2;
            }
            if (oi.z == 3 && oi.cheb_r >= 3 && oi.cheb_r <= 4 && r <= 4.0) {
                g.state[k] = 2; // overhangs by 1-2 steps from r=2, z=3! Never drains repair budget!
            }
        } else if (tid == 5) {
            // Pure iron inner shell + wood checkerboard ram field (max compactness!)
            if (oi.z == 0 && oi.cheb_r <= 8) g.state[k] = (oi.cheb_r <= 3) ? 2 : 4;
            if (oi.cheb_r <= 2 && oi.z <= 2) {
                if (r <= 2.0) g.state[k] = 3;
                else g.state[k] = 2;
            }
            if (oi.cheb_r <= 2 && oi.z == 3 && r <= 2.2) g.state[k] = 2;
        } else if (tid == 6) {
            // Orthogonal heavy ram corridors (oy <= 13), lighter diagonals
            if (oi.z == 0 && oi.cheb_r <= 9) {
                if (oi.oy <= 13 && oi.cheb_r <= 6) g.state[k] = 2;
                else g.state[k] = 4;
            }
            if ((r / 3.1)*(r / 3.1) + (dz / 3.8)*(dz / 3.8) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else g.state[k] = 2;
            }
        } else if (tid == 7) {
            // Encased pure wood at (12,12,2) + stone dome around/above it!
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            if ((r / 3.2)*(r / 3.2) + (dz / 4.2)*(dz / 4.2) <= 1.0) {
                if (oi.z == 2 && oi.cheb_r == 1) g.state[k] = 1; // 4 wood on top of core, covered by z=3,4 stone!
                else if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else g.state[k] = 2;
            }
        } else if (tid == 8) {
            // Medium-large dome dr=3.6, mz=4.3 with priority inner-only repair
            if (oi.z == 0 && oi.cheb_r <= 6) g.state[k] = (oi.cheb_r <= 4) ? 2 : 4;
            if ((r / 3.5)*(r / 3.5) + (dz / 4.2)*(dz / 4.2) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else g.state[k] = 2;
            }
            for (int c = 0; c < g_num_cols; ++c) g.col_prio[c] = 2;
        } else {
            // Very low cost (~350) high-repair stone+wood shell
            if (oi.z == 0 && oi.cheb_r <= 7) g.state[k] = (oi.cheb_r <= 3) ? 2 : 4;
            if ((r / 2.4)*(r / 2.4) + (dz / 3.1)*(dz / 3.1) <= 1.0) {
                if (oi.z == 0 && oi.cheb_r == 2 && oi.oy == 12) g.state[k] = 3;
                else g.state[k] = 2;
            }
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
    auto t_start = std::chrono::steady_clock::now();

    void* ds_train = create_dataset(500, 2026121901ULL);
    void* ds_val   = create_dataset(1500, 2026121902ULL);

    std::vector<int> weighted_orbits;
    for (int k = 0; k < nb; ++k) {
        int w = (g_orbits[k].cheb_r <= 3) ? 5 : (g_orbits[k].cheb_r <= 5 ? 2 : 1);
        for (int i = 0; i < w; ++i) weighted_orbits.push_back(k);
    }

    const int NUM_THREADS = 10;
    std::vector<Genome> thread_best(NUM_THREADS);
    std::vector<double> thread_best_sc(NUM_THREADS, -1.0);
    std::atomic<long long> total_evals{0};

    // Evaluate initial seeds first!
    for (int t = 0; t < NUM_THREADS; ++t) {
        Genome s = make_seed(t);
        int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
        int n = genome_to_blocks(s, xs, ys, zs, ts, cost);
        double sc = (n > 0) ? evaluate_fort(ds_train, n, xs, ys, zs, ts, nullptr) : -1.0;
        printf("Seed %d initial: train(500)=%.3f | cost=%d (rep=%d) | blocks=%d\n", t, sc, cost, 1000-cost, n);
    }

    auto worker = [&](int tid) {
        std::mt19937_64 rng(7777 + tid * 104729);
        Genome cur = make_seed(tid);
        double cur_sc = eval_genome(ds_train, cur);
        if (cur_sc < 0) {
            cur = make_seed(0);
            cur_sc = eval_genome(ds_train, cur);
        }
        Genome best = cur;
        double best_sc = cur_sc;

        std::uniform_real_distribution<double> u01(0.0, 1.0);
        std::uniform_int_distribution<int> orb_pick(0, (int)weighted_orbits.size() - 1);
        std::uniform_int_distribution<int> col_pick(0, g_num_cols - 1);
        std::uniform_int_distribution<int> pr_pick(0, 5);

        auto pick_state = [&]() -> uint8_t {
            double p = u01(rng);
            if (p < 0.42) return 0; // empty (prevents bloat!)
            if (p < 0.62) return 2; // stone
            if (p < 0.72) return 1; // wood
            if (p < 0.80) return 3; // iron
            if (p < 0.86) return 4; // checker wood 0
            if (p < 0.92) return 5; // checker wood 1
            if (p < 0.95) return 6; // composite 0
            if (p < 0.98) return 7; // composite 1
            return (p < 0.99) ? 8 : 9;
        };

        int iter = 0;
        while (true) {
            if ((iter & 31) == 0) {
                double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
                if (elapsed > 26.0) break;
            }
            ++iter;
            double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            double progress = std::min(1.0, elapsed / 26.0);
            // Very low temperature micro-SA so we climb steadily without random-walk bloat!
            double temp = 0.025 * std::pow(0.0005 / 0.025, progress);

            Genome cand = cur;
            double r = u01(rng);
            if (r < 0.65) {
                int k = weighted_orbits[orb_pick(rng)];
                uint8_t ns = pick_state();
                if (ns == cand.state[k]) ns = (cand.state[k] == 0) ? 2 : 0;
                cand.state[k] = ns;
            } else if (r < 0.88) {
                int k1 = weighted_orbits[orb_pick(rng)];
                int k2 = weighted_orbits[orb_pick(rng)];
                cand.state[k1] = pick_state();
                cand.state[k2] = pick_state();
            } else {
                int c = col_pick(rng);
                cand.col_prio[c] = (uint8_t)pr_pick(rng);
            }

            double sc = eval_genome(ds_train, cand);
            total_evals.fetch_add(1, std::memory_order_relaxed);
            if (sc < 0.0) continue;

            double diff = sc - cur_sc;
            if (diff >= 0.0 || u01(rng) < std::exp(diff / temp)) {
                cur = std::move(cand);
                cur_sc = sc;
                if (sc > best_sc) {
                    best = cur;
                    best_sc = sc;
                }
            }
            if ((iter % 300) == 0 && cur_sc < best_sc - 0.05) {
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

    printf("Stage 1 finished (%lld evals):\n", (long long)total_evals.load());
    int best_tid = 0;
    double best_val = -1.0;
    for (int t = 0; t < NUM_THREADS; ++t) {
        int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
        int n = genome_to_blocks(thread_best[t], xs, ys, zs, ts, cost);
        double vsc = evaluate_fort(ds_val, n, xs, ys, zs, ts, nullptr);
        printf("  Thread %d: train(500)=%.3f | val(1500)=%.3f | cost=%d (rep=%d) | blocks=%d\n",
               t, thread_best_sc[t], vsc, cost, 1000 - cost, n);
        if (vsc > best_val) {
            best_val = vsc;
            best_tid = t;
        }
    }

    // Stage 2: Persistent thread-pool greedy coordinate descent on ds_val (1500 sieges)!
    // Sort orbit order inner-first so most impactful cells polish first!
    std::vector<int> polish_order(nb);
    for (int k = 0; k < nb; ++k) polish_order[k] = k;
    std::sort(polish_order.begin(), polish_order.end(), [&](int a, int b) {
        if (g_orbits[a].dist_sq != g_orbits[b].dist_sq) return g_orbits[a].dist_sq < g_orbits[b].dist_sq;
        return g_orbits[a].z < g_orbits[b].z;
    });

    Genome champ = thread_best[best_tid];
    double champ_sc = best_val;
    printf("Stage 2 inner-first coordinate polishing from val=%.3f...\n", champ_sc);

    for (int pass = 0; pass < 3; ++pass) {
        bool improved = false;
        // Batch 2 orbits at a time = ~18 candidates across 10 threads!
        for (int idx = 0; idx < nb; ++idx) {
            double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (elapsed > 52.0) break;
            int k = polish_order[idx];

            Genome cands[16];
            double cand_scores[16];
            int nc = 0;
            for (int st = 0; st < 10; ++st) {
                if (st == champ.state[k]) continue;
                cands[nc] = champ;
                cands[nc].state[k] = (uint8_t)st;
                nc++;
            }

            std::vector<std::thread> pthreads;
            for (int t = 0; t < NUM_THREADS; ++t) {
                pthreads.emplace_back([&, t]() {
                    for (int c = t; c < nc; c += NUM_THREADS) {
                        cand_scores[c] = eval_genome(ds_val, cands[c]);
                    }
                });
            }
            for (auto& th : pthreads) th.join();

            int win = -1;
            double win_sc = champ_sc;
            for (int c = 0; c < nc; ++c) {
                if (cand_scores[c] > win_sc + 1e-6) {
                    win_sc = cand_scores[c];
                    win = c;
                }
            }
            if (win >= 0) {
                champ = cands[win];
                champ_sc = win_sc;
                improved = true;
            }
        }
        // Also polish column priorities!
        for (int col = 0; col < g_num_cols; ++col) {
            double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
            if (elapsed > 55.0) break;
            Genome cands[6];
            double cand_scores[6];
            int nc = 0;
            for (int pr = 0; pr < 6; ++pr) {
                if (pr == champ.col_prio[col]) continue;
                cands[nc] = champ;
                cands[nc].col_prio[col] = (uint8_t)pr;
                nc++;
            }
            std::vector<std::thread> pthreads;
            for (int t = 0; t < nc; ++t) {
                pthreads.emplace_back([&, t]() {
                    cand_scores[t] = eval_genome(ds_val, cands[t]);
                });
            }
            for (auto& th : pthreads) th.join();
            for (int c = 0; c < nc; ++c) {
                if (cand_scores[c] > champ_sc + 1e-6) {
                    champ_sc = cand_scores[c];
                    champ = cands[c];
                    improved = true;
                }
            }
        }

        int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
        int n = genome_to_blocks(champ, xs, ys, zs, ts, cost);
        printf("  Pass %d: val(1500)=%.3f | cost=%d (rep=%d) | blocks=%d\n", pass+1, champ_sc, cost, 1000-cost, n);
        if (!improved) break;
    }

    void* ds_test = create_dataset(3000, 555666777ULL);
    int xs[1024], ys[1024], zs[1024], ts[1024], cost = 0;
    int n = genome_to_blocks(champ, xs, ys, zs, ts, cost);
    double test_sc = evaluate_fort(ds_test, n, xs, ys, zs, ts, nullptr);
    printf("FINAL CHAMP: unseen(3000)=%.3f | cost=%d (repair=%d) | blocks=%d\n", test_sc, cost, 1000-cost, n);

    save_genome_json(champ, "fort_opt2.json");
    free_dataset(ds_train);
    free_dataset(ds_val);
    free_dataset(ds_test);
    return 0;
}
