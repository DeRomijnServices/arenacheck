#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Grid 24x24x10 = 5760 cells. Index = (z * 24 + y) * 24 + x
#define NX 24
#define NY 24
#define NZ 10
#define NCELLS 5760

static inline int idx3(int x, int y, int z) {
    return (z * 24 + y) * 24 + x;
}

static inline int is_core_idx(int idx) {
    int z = idx / 576;
    if (z > 1) return 0;
    int rem = idx % 576;
    int y = rem / 24;
    int x = rem % 24;
    return (x == 11 || x == 12) && (y == 11 || y == 12);
}

static inline int is_core_top_idx(int idx) {
    int z = idx / 576;
    if (z != 2) return 0;
    int rem = idx % 576;
    int y = rem / 24;
    int x = rem % 24;
    return (x == 11 || x == 12) && (y == 11 || y == 12);
}

static void prune_unsupported(int16_t *hp, uint8_t *btype, int *active_list, int *n_active) {
    uint8_t dist[NCELLS];
    memset(dist, 99, sizeof(dist));
    int dq[NCELLS * 2];
    int head = NCELLS, tail = NCELLS;

    int na = *n_active;
    for (int i = 0; i < na; i++) {
        int c = active_list[i];
        if (hp[c] > 0) {
            int z = c / 576;
            if (z == 0 || is_core_top_idx(c)) {
                dist[c] = 0;
                dq[--head] = c;
            }
        }
    }

    while (head < tail) {
        int c = dq[head++];
        uint8_t d = dist[c];
        int z = c / 576;
        int rem = c % 576;
        int y = rem / 24;
        int x = rem % 24;

        if (z + 1 < NZ) {
            int up = c + 576;
            if (hp[up] > 0 && d < dist[up]) {
                dist[up] = d;
                dq[--head] = up;
            }
        }
        if (d < 2) {
            uint8_t nd = d + 1;
            if (x + 1 < NX) { int nb = c + 1;  if (hp[nb] > 0 && nd < dist[nb]) { dist[nb] = nd; dq[tail++] = nb; } }
            if (x - 1 >= 0) { int nb = c - 1;  if (hp[nb] > 0 && nd < dist[nb]) { dist[nb] = nd; dq[tail++] = nb; } }
            if (y + 1 < NY) { int nb = c + 24; if (hp[nb] > 0 && nd < dist[nb]) { dist[nb] = nd; dq[tail++] = nb; } }
            if (y - 1 >= 0) { int nb = c - 24; if (hp[nb] > 0 && nd < dist[nb]) { dist[nb] = nd; dq[tail++] = nb; } }
        }
    }

    int write = 0;
    for (int i = 0; i < na; i++) {
        int c = active_list[i];
        if (hp[c] > 0) {
            if (dist[c] <= 2) {
                active_list[write++] = c;
            } else {
                hp[c] = 0;
                btype[c] = 0;
            }
        }
    }
    *n_active = write;
}

// Fire directions: up (+z), +x, -x, +y, -y, down (-z)
static const int FDX[6] = {0, 1, -1, 0, 0, 0};
static const int FDY[6] = {0, 0, 0, 1, -1, 0};
static const int FDZ[6] = {1, 0, 0, 0, 0, -1};

// Packed sieges format:
// For each siege: 40 waves.
// wave_offsets[siege * 40 + w] .. wave_offsets[siege * 40 + w + 1] indexes shots.
// Each shot: kind (0=B/R, 1=F), dmg, path_start, path_len in flat_paths[] (cell indices 0..5759).
typedef struct {
    int kind;
    int dmg;
    int start;
    int len;
} Shot;

double eval_fort_c(
    int n_blocks,
    const int *block_cells,
    const uint8_t *block_types, // 1=wood, 2=stone, 3=iron
    const int *block_costs,
    const int16_t *block_hps,
    int n_sieges,
    const int *wave_shot_offsets, // length n_sieges * 40 + 1
    const Shot *shots,
    const int16_t *flat_paths,
    int *out_scores
) {
    int init_cost = 0;
    for (int i = 0; i < n_blocks; i++) init_cost += block_costs[i];
    if (init_cost > 1000) return -1.0;

    int16_t hp[NCELLS];
    uint8_t btype[NCELLS];
    int active_list[NCELLS];
    uint8_t visited[NCELLS];
    memset(visited, 0, sizeof(visited));

    long total_score = 0;

    for (int s = 0; s < n_sieges; s++) {
        memset(hp, 0, sizeof(hp));
        memset(btype, 0, sizeof(btype));
        int n_active = 0;
        for (int i = 0; i < n_blocks; i++) {
            int c = block_cells[i];
            hp[c] = block_hps[i];
            btype[c] = block_types[i];
            active_list[n_active++] = c;
        }
        int coins = 1000 - init_cost;
        int core_hp = 100;
        int survived = 40;

        for (int w = 0; w < 40; w++) {
            int s0 = wave_shot_offsets[s * 40 + w];
            int s1 = wave_shot_offsets[s * 40 + w + 1];
            for (int si = s0; si < s1; si++) {
                Shot sh = shots[si];
                const int16_t *p = flat_paths + sh.start;
                if (sh.kind == 1) {
                    // Fire pot
                    for (int pi = 0; pi < sh.len; pi++) {
                        int c = p[pi];
                        if (is_core_idx(c)) break;
                        if (hp[c] > 0) {
                            if (btype[c] == 1) { // wood
                                int burned[8];
                                int nb_cnt = 0;
                                burned[nb_cnt++] = c;
                                visited[c] = 1;
                                int q[8];
                                int qh = 0, qt = 0;
                                q[qt++] = c;
                                while (qh < qt && nb_cnt < 8) {
                                    int cur = q[qh++];
                                    int cz = cur / 576;
                                    int crem = cur % 576;
                                    int cy = crem / 24;
                                    int cx = crem % 24;
                                    for (int d = 0; d < 6; d++) {
                                        int nx = cx + FDX[d];
                                        int ny = cy + FDY[d];
                                        int nz = cz + FDZ[d];
                                        if (nx >= 0 && nx < NX && ny >= 0 && ny < NY && nz >= 0 && nz < NZ) {
                                            int nxt = idx3(nx, ny, nz);
                                            if (!visited[nxt] && hp[nxt] > 0 && btype[nxt] == 1) {
                                                visited[nxt] = 1;
                                                burned[nb_cnt++] = nxt;
                                                if (nb_cnt == 8) break;
                                                q[qt++] = nxt;
                                            }
                                        }
                                    }
                                }
                                for (int bi = 0; bi < nb_cnt; bi++) {
                                    int bc = burned[bi];
                                    visited[bc] = 0;
                                    hp[bc] = 0;
                                    btype[bc] = 0;
                                }
                                prune_unsupported(hp, btype, active_list, &n_active);
                            }
                            break;
                        }
                    }
                } else {
                    int rem = sh.dmg;
                    for (int pi = 0; pi < sh.len; pi++) {
                        int c = p[pi];
                        if (is_core_idx(c)) {
                            core_hp -= rem;
                            break;
                        }
                        if (hp[c] > 0) {
                            if (rem < hp[c]) {
                                hp[c] -= rem;
                                rem = 0;
                                break;
                            } else {
                                rem -= hp[c];
                                hp[c] = 0;
                                btype[c] = 0;
                                prune_unsupported(hp, btype, active_list, &n_active);
                                if (rem == 0) break;
                            }
                        }
                    }
                }
                if (core_hp <= 0) {
                    survived = w;
                    break;
                }
            }
            if (core_hp <= 0) break;

            // End of wave repair walk
            for (int i = 0; i < n_blocks; i++) {
                int c = block_cells[i];
                if (hp[c] == 0 && coins >= block_costs[i]) {
                    int z = c / 576;
                    if (z == 0 || is_core_top_idx(c) || hp[c - 576] > 0) {
                        coins -= block_costs[i];
                        hp[c] = block_hps[i];
                        btype[c] = block_types[i];
                        active_list[n_active++] = c;
                    }
                }
            }
        }
        if (out_scores) out_scores[s] = survived;
        total_score += survived;
    }
    return (double)total_score / (double)n_sieges;
}
