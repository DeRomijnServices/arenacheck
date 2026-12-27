#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

struct EvalResult {
    int valid;
    int error_code;
    double cost;
    int score;
    double continuous_first_fail;
    int num_broken;
    int first_broken;
    double max_disp_at_pass;
    double max_ratio_at_pass;
    int fail_mode;
    int fail_p;
};

extern "C" {
void evaluate_bridge(
    int n_user,
    const double* user_xy,
    int n_beams,
    const int* beam_uv_mat,
    int max_train_cap,
    int fast_mode,
    int* broken_order_out,
    EvalResult* res
);
void inspect_forces_at_W(
    int n_user,
    const double* user_xy,
    int n_beams,
    const int* beam_uv_mat,
    int W_target,
    double* out_max_pull,
    double* out_max_push,
    double* out_max_ratio,
    double* out_max_disp
);
}

// Minimal reader for our compact format exported by Python, and exporter back to bridge.json!
struct State {
    int n_user;
    std::vector<std::string> jnames;
    std::vector<double> xy; // 2 * n_user
    std::vector<int> mirror_j; // mirror index among ALL joints (0..19+n_user-1), or -1
    int n_beams;
    std::vector<int> beams; // 3 * n_beams: u, v, mat
};

static const char* BUILTIN_NAMES[19] = {
    "T0", "T12", "L1", "R1", "L2", "R2", "LB", "RB",
    "T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8", "T9", "T10", "T11"
};
static const double BUILTIN_XY[19][2] = {
    {0,0},{48,0},{0,-4},{48,-4},{0,-8},{48,-8},{-12,0},{60,0},
    {4,0},{8,0},{12,0},{16,0},{20,0},{24,0},{28,0},{32,0},{36,0},{40,0},{44,0}
};
static const char* MAT_NAME[4] = {"track", "wood", "steel", "cable"};

static void recompute_mirrors(State& st) {
    int tot = 19 + st.n_user;
    st.mirror_j.assign(tot, -1);
    auto get_xy = [&](int idx, double& x, double& y) {
        if (idx < 19) { x = BUILTIN_XY[idx][0]; y = BUILTIN_XY[idx][1]; }
        else { x = st.xy[2*(idx-19)]; y = st.xy[2*(idx-19)+1]; }
    };
    for (int i = 0; i < tot; ++i) {
        double xi, yi; get_xy(i, xi, yi);
        double mx = std::round((48.0 - xi) * 10.0) / 10.0;
        double my = std::round(yi * 10.0) / 10.0;
        for (int j = 0; j < tot; ++j) {
            double xj, yj; get_xy(j, xj, yj);
            if (std::abs(xj - mx) < 0.05 && std::abs(yj - my) < 0.05) {
                st.mirror_j[i] = j;
                break;
            }
        }
    }
}

static void write_bridge_json(const State& st, const char* path) {
    std::string tmp = std::string(path) + ".tmp_cpp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "{\"joints\":{");
    auto jname = [&](int idx) -> const char* {
        return (idx < 19) ? BUILTIN_NAMES[idx] : st.jnames[idx - 19].c_str();
    };
    for (int i = 0; i < st.n_user; ++i) {
        if (i > 0) std::fprintf(f, ",");
        double rx = std::round(st.xy[2*i] * 10.0) / 10.0;
        double ry = std::round(st.xy[2*i+1] * 10.0) / 10.0;
        std::fprintf(f, "\"%s\":[%.1f,%.1f]", st.jnames[i].c_str(), rx, ry);
    }
    std::fprintf(f, "},\"beams\":[");
    for (int i = 0; i < st.n_beams; ++i) {
        if (i > 0) std::fprintf(f, ",");
        int u = st.beams[3*i], v = st.beams[3*i+1], m = st.beams[3*i+2];
        std::fprintf(f, "[\"%s\",\"%s\",\"%s\"]", jname(u), jname(v), MAT_NAME[m]);
    }
    std::fprintf(f, "]}");
    std::fclose(f);
    std::rename(tmp.c_str(), path);
}

int main(int argc, char** argv) {
    double max_sec = (argc > 1) ? std::atof(argv[1]) : 20.0;
    const char* in_txt = (argc > 2) ? argv[2] : "state.txt";

    std::ifstream fin(in_txt);
    if (!fin) { std::cerr << "Cannot open " << in_txt << "\n"; return 1; }
    State cur;
    fin >> cur.n_user;
    cur.jnames.resize(cur.n_user);
    cur.xy.resize(2 * cur.n_user);
    for (int i = 0; i < cur.n_user; ++i) {
        fin >> cur.jnames[i] >> cur.xy[2*i] >> cur.xy[2*i+1];
    }
    fin >> cur.n_beams;
    cur.beams.resize(3 * cur.n_beams);
    for (int i = 0; i < cur.n_beams; ++i) {
        fin >> cur.beams[3*i] >> cur.beams[3*i+1] >> cur.beams[3*i+2];
    }
    recompute_mirrors(cur);

    EvalResult best_full;
    evaluate_bridge(cur.n_user, cur.xy.data(), cur.n_beams, cur.beams.data(), 2000, 0, nullptr, &best_full);
    EvalResult cur_res;
    evaluate_bridge(cur.n_user, cur.xy.data(), cur.n_beams, cur.beams.data(), 2000, 1, nullptr, &cur_res);

    State best = cur;
    EvalResult best_fast = cur_res;
    std::printf("C++ Optimizer start: full_score=%d fast_score=%d (cff=%.2f) cost=%.1f beams=%d\n",
                best_full.score, cur_res.score, cur_res.continuous_first_fail, cur_res.cost, cur.n_beams);

    std::mt19937 rng(42);
    struct timespec ts0, ts1;
    clock_gettime(CLOCK_MONOTONIC, &ts0);
    auto elapsed = [&]() {
        clock_gettime(CLOCK_MONOTONIC, &ts1);
        return (ts1.tv_sec - ts0.tv_sec) + 1e-9 * (ts1.tv_nsec - ts0.tv_nsec);
    };

    double pull[162], push[162], ratio[162], max_disp = 0.0;
    int evals = 0;

    while (elapsed() < max_sec) {
        State cand = cur;
        int move_type = rng() % 100;

        if (move_type < 45) {
            // Smart force-guided beam move: upgrade bottleneck + downgrade/remove slack beam!
            int W_probe = std::max(21, cur_res.score + 1);
            inspect_forces_at_W(cand.n_user, cand.xy.data(), cand.n_beams, cand.beams.data(), W_probe, pull, push, ratio, &max_disp);

            // Pick one of top bottleneck user beams
            std::vector<std::pair<double, int>> br;
            for (int i = 0; i < cand.n_beams; ++i) br.push_back({ratio[12 + i], i});
            std::sort(br.begin(), br.end());

            int hi_rank = (int)br.size() - 1 - (rng() % std::min(5, std::max(1, (int)br.size())));
            int b_hi = br[hi_rank].second;
            int u = cand.beams[3*b_hi], v = cand.beams[3*b_hi+1], m = cand.beams[3*b_hi+2];
            bool sym = (rng() % 100) < 75;
            int mu = (u < (int)cand.mirror_j.size()) ? cand.mirror_j[u] : -1;
            int mv = (v < (int)cand.mirror_j.size()) ? cand.mirror_j[v] : -1;

            int action = rng() % 3;
            if (action == 0) {
                // Upgrade material of b_hi (and mirror if found): wood->cable, wood->steel, cable->steel
                int new_m = (m == 1) ? ((push[12+b_hi] < 0.1 && (rng()%2==0)) ? 3 : 2) : 2;
                cand.beams[3*b_hi+2] = new_m;
                if (sym && mu >= 0 && mv >= 0 && !(mu == u && mv == v) && !(mu == v && mv == u)) {
                    for (int j = 0; j < cand.n_beams; ++j) {
                        if (((cand.beams[3*j]==mu && cand.beams[3*j+1]==mv) || (cand.beams[3*j]==mv && cand.beams[3*j+1]==mu)) && cand.beams[3*j+2]==m) {
                            cand.beams[3*j+2] = new_m; break;
                        }
                    }
                }
            } else if (action == 1 && cand.n_beams <= 148) {
                // Add parallel wood or cable on bottleneck edge (+ mirror)
                int add_m = (push[12+b_hi] < 0.1 && (rng()%3 != 0)) ? 3 : 1;
                cand.beams.push_back(u); cand.beams.push_back(v); cand.beams.push_back(add_m);
                cand.n_beams++;
                if (sym && cand.n_beams <= 149 && mu >= 0 && mv >= 0 && !(mu == u && mv == v) && !(mu == v && mv == u)) {
                    cand.beams.push_back(mu); cand.beams.push_back(mv); cand.beams.push_back(add_m);
                    cand.n_beams++;
                }
            } else {
                // Only downgrade/remove a low-ratio beam to free coins!
            }

            // Optionally also downgrade/remove 1 or 2 low-ratio beams to stay <= 800 coins!
            int n_trim = (action == 2) ? 1 : ((rng() % 3 == 0) ? 0 : 1);
            for (int t = 0; t < n_trim && cand.n_beams > 20; ++t) {
                int lo_idx = br[rng() % std::min(12, (int)br.size())].second;
                if (lo_idx >= cand.n_beams || lo_idx == b_hi) continue;
                int lu = cand.beams[3*lo_idx], lv = cand.beams[3*lo_idx+1], lm = cand.beams[3*lo_idx+2];
                int lmu = (lu < (int)cand.mirror_j.size()) ? cand.mirror_j[lu] : -1;
                int lmv = (lv < (int)cand.mirror_j.size()) ? cand.mirror_j[lv] : -1;
                if (lm == 2) {
                    // steel -> wood or cable
                    int nm = (rng() % 2 == 0) ? 1 : 3;
                    cand.beams[3*lo_idx+2] = nm;
                    if (sym && lmu >= 0 && lmv >= 0) {
                        for (int j = 0; j < cand.n_beams; ++j) {
                            if (j != lo_idx && ((cand.beams[3*j]==lmu && cand.beams[3*j+1]==lmv) || (cand.beams[3*j]==lmv && cand.beams[3*j+1]==lmu)) && cand.beams[3*j+2]==2) {
                                cand.beams[3*j+2] = nm; break;
                            }
                        }
                    }
                } else if (lm == 3 && (rng() % 2 == 0)) {
                    // cable -> wood (1.5 -> 1.0 coin/m!)
                    cand.beams[3*lo_idx+2] = 1;
                    if (sym && lmu >= 0 && lmv >= 0) {
                        for (int j = 0; j < cand.n_beams; ++j) {
                            if (j != lo_idx && ((cand.beams[3*j]==lmu && cand.beams[3*j+1]==lmv) || (cand.beams[3*j]==lmv && cand.beams[3*j+1]==lmu)) && cand.beams[3*j+2]==3) {
                                cand.beams[3*j+2] = 1; break;
                            }
                        }
                    }
                } else {
                    // Delete beam lo_idx (only if endpoint joints still have other beams!)
                    int deg_u = 0, deg_v = 0;
                    for (int j = 0; j < cand.n_beams; ++j) {
                        if (cand.beams[3*j]==lu || cand.beams[3*j+1]==lu) deg_u++;
                        if (cand.beams[3*j]==lv || cand.beams[3*j+1]==lv) deg_v++;
                    }
                    if ((lu < 19 || deg_u >= 2) && (lv < 19 || deg_v >= 2)) {
                        cand.beams.erase(cand.beams.begin() + 3*lo_idx, cand.beams.begin() + 3*lo_idx + 3);
                        cand.n_beams--;
                        if (sym && lmu >= 0 && lmv >= 0) {
                            for (int j = 0; j < cand.n_beams; ++j) {
                                if (((cand.beams[3*j]==lmu && cand.beams[3*j+1]==lmv) || (cand.beams[3*j]==lmv && cand.beams[3*j+1]==lmu)) && cand.beams[3*j+2]==lm) {
                                    int du2 = 0, dv2 = 0;
                                    for (int q = 0; q < cand.n_beams; ++q) {
                                        if (cand.beams[3*q]==lmu || cand.beams[3*q+1]==lmu) du2++;
                                        if (cand.beams[3*q]==lmv || cand.beams[3*q+1]==lmv) dv2++;
                                    }
                                    if ((lmu < 19 || du2 >= 2) && (lmv < 19 || dv2 >= 2)) {
                                        cand.beams.erase(cand.beams.begin() + 3*j, cand.beams.begin() + 3*j + 3);
                                        cand.n_beams--;
                                    }
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        } else {
            // Coordinate move (symmetric 80% of the time)
            int ji = rng() % cand.n_user;
            int full_ji = 19 + ji;
            int m_full = cand.mirror_j[full_ji];
            static const double steps[8] = {-0.5, -0.3, -0.2, -0.1, 0.1, 0.2, 0.3, 0.5};
            double dx = steps[rng() % 8];
            double dy = steps[rng() % 8];
            if (rng() % 3 == 0) dx = 0.0;
            else if (rng() % 2 == 0) dy = 0.0;
            if (std::abs(cand.xy[2*ji] - 24.0) < 0.05 && m_full == full_ji) dx = 0.0;

            cand.xy[2*ji] = std::round((cand.xy[2*ji] + dx) * 10.0) / 10.0;
            cand.xy[2*ji+1] = std::round((cand.xy[2*ji+1] + dy) * 10.0) / 10.0;
            if (m_full >= 19 && m_full != full_ji && (rng() % 100 < 85)) {
                int mji = m_full - 19;
                cand.xy[2*mji] = std::round((48.0 - cand.xy[2*ji]) * 10.0) / 10.0;
                cand.xy[2*mji+1] = cand.xy[2*ji+1];
            }
            recompute_mirrors(cand);
        }

        EvalResult r;
        evaluate_bridge(cand.n_user, cand.xy.data(), cand.n_beams, cand.beams.data(), 2000, 1, nullptr, &r);
        evals++;
        if (!r.valid) continue;

        double cur_obj = cur_res.score + 0.45 * (cur_res.continuous_first_fail - cur_res.score) - 0.0002 * cur_res.cost;
        double new_obj = r.score + 0.45 * (r.continuous_first_fail - r.score) - 0.0002 * r.cost;
        double temp = 0.35 * std::max(0.02, 1.0 - elapsed() / max_sec);

        bool accept = (new_obj >= cur_obj);
        if (!accept && (new_obj > cur_obj - 2.0)) {
            double prob = std::exp((new_obj - cur_obj) / temp);
            if (std::uniform_real_distribution<double>(0.0, 1.0)(rng) < prob) accept = true;
        }
        if (accept) {
            cur = cand;
            cur_res = r;
        }

        if (r.score > best_fast.score || (r.score == best_fast.score && r.cost < best_fast.cost - 0.05)) {
            // Verify with exact sequential evaluator!
            EvalResult rf;
            evaluate_bridge(cand.n_user, cand.xy.data(), cand.n_beams, cand.beams.data(), 2000, 0, nullptr, &rf);
            if (rf.valid && (rf.score > best_full.score || (rf.score == best_full.score && rf.cost < best_full.cost - 0.05))) {
                best = cand;
                best_fast = r;
                best_full = rf;
                write_bridge_json(best, "bridge.json");
                std::printf("  [%.1fs, evals=%d] NEW BEST FULL SCORE = %d t (cost=%.1f, beams=%d)\n",
                            elapsed(), evals, best_full.score, best_full.cost, best.n_beams);
                std::fflush(stdout);
                cur = best;
                cur_res = best_fast;
            }
        }
    }

    std::printf("Done! Total evals=%d, Final Best Score=%d t (cost=%.1f)\n", evals, best_full.score, best_full.cost);
    return 0;
}
