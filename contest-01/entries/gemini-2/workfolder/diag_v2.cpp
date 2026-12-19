// Quick standalone C++ diagnostic & optimizer prototype check
#include "sim.cpp"
#include <cstdio>

void diagnose(SiegeDataset* ds, int n, const int* xs, const int* ys, const int* zs, const int* types) {
    CompiledFort cf;
    compile_fort(n, xs, ys, zs, types, cf);
    int16_t hp[1024];
    uint32_t vis[1024];
    std::memset(vis, 0, sizeof(vis));
    uint32_t stamp = 1;

    int died_boulder = 0, died_ram = 0, survived_40 = 0;
    long long coins_left_at_death = 0;
    long long standing_value_at_death = 0;
    long long boulder_core_dmg = 0, ram_core_dmg = 0;
    long long fire_burned_blocks = 0;
    int death_wave_hist[42] = {0};

    for (int s = 0; s < ds->num_sieges; ++s) {
        std::memcpy(hp, cf.bstr, n * sizeof(int16_t));
        int standing_count = n;
        int coins = 1000 - cf.initial_cost;
        int core_hp = 100;
        int survived = 0;
        ShotType killer = SHOT_BOULDER;

        for (int w = 0; w < 40; ++w) {
            const WaveData& wd = ds->waves[s * 40 + w];
            for (int si = 0; si < wd.shot_len; ++si) {
                const Shot& sh = ds->shots[wd.shot_offset + si];
                const int16_t* p = ds->paths.data() + sh.path_offset;
                int plen = sh.path_len;
                if (sh.type == SHOT_FIRE) {
                    for (int k = 0; k < plen; ++k) {
                        int16_t cell = p[k];
                        if (cell == -1) break;
                        int bid = cf.cell_to_id[cell];
                        if (bid >= 0 && hp[bid] > 0) {
                            if (cf.btype[bid] == 1) {
                                int fq[8], fcnt = 0;
                                hp[bid] = 0; --standing_count; fq[fcnt++] = bid;
                                for (int fh = 0; fh < fcnt && fcnt < 8; ++fh) {
                                    int u = fq[fh];
                                    for (int d = 0; d < 6; ++d) {
                                        int v = cf.fire_nb[u][d];
                                        if (v >= 0 && hp[v] > 0) {
                                            hp[v] = 0; --standing_count; fq[fcnt++] = v;
                                            if (fcnt == 8) break;
                                        }
                                    }
                                }
                                fire_burned_blocks += fcnt;
                                enforce_support(cf, hp, vis, stamp, standing_count);
                            }
                            break;
                        }
                    }
                } else {
                    int dmg = sh.dmg;
                    for (int k = 0; k < plen; ++k) {
                        int16_t cell = p[k];
                        if (cell == -1) {
                            core_hp -= dmg;
                            if (sh.type == SHOT_RAM) ram_core_dmg += dmg;
                            else boulder_core_dmg += dmg;
                            killer = sh.type;
                            break;
                        }
                        int bid = cf.cell_to_id[cell];
                        if (bid >= 0 && hp[bid] > 0) {
                            if (hp[bid] > dmg) { hp[bid] -= (int16_t)dmg; break; }
                            else {
                                dmg -= hp[bid]; hp[bid] = 0; --standing_count;
                                enforce_support(cf, hp, vis, stamp, standing_count);
                                if (dmg == 0) break;
                            }
                        }
                    }
                    if (core_hp <= 0) break;
                }
            }
            if (core_hp <= 0) {
                if (killer == SHOT_RAM) died_ram++; else died_boulder++;
                coins_left_at_death += coins;
                int sv = 0;
                for (int i = 0; i < n; ++i) if (hp[i] > 0) sv += cf.bcost[i] * hp[i] / cf.bstr[i];
                standing_value_at_death += sv;
                death_wave_hist[w + 1]++;
                break;
            }
            ++survived;
            if (w < 39 && coins > 0 && standing_count < n) {
                for (int i = 0; i < n; ++i) {
                    if (hp[i] == 0 && coins >= cf.bcost[i]) {
                        int bel = cf.below_id[i];
                        if (bel == -2 || (bel >= 0 && hp[bel] > 0)) {
                            hp[i] = cf.bstr[i]; coins -= cf.bcost[i]; ++standing_count;
                            if (coins == 0) break;
                        }
                    }
                }
            }
        }
        if (core_hp > 0) survived_40++;
    }
    int deaths = died_boulder + died_ram;
    printf("Initial cost: %d, Repair bank: %d\n", cf.initial_cost, 1000 - cf.initial_cost);
    printf("Deaths: boulder=%d (%.1f%%), ram=%d (%.1f%%), survived40=%d\n",
           died_boulder, 100.0*died_boulder/ds->num_sieges, died_ram, 100.0*died_ram/ds->num_sieges, survived_40);
    printf("Core dmg per siege: boulder=%.1f, ram=%.1f | fire burned blocks/siege=%.1f\n",
           (double)boulder_core_dmg/ds->num_sieges, (double)ram_core_dmg/ds->num_sieges, (double)fire_burned_blocks/ds->num_sieges);
    if (deaths > 0) {
        printf("Avg unspent coins at death: %.1f | Avg remaining standing fort value at death: %.1f coins\n",
               (double)coins_left_at_death/deaths, (double)standing_value_at_death/deaths);
    }
    printf("Death wave distribution: ");
    for (int w = 1; w <= 25; ++w) if (death_wave_hist[w]) printf("W%d:%d ", w, death_wave_hist[w]);
    printf("\n");
}

int main() {
    FILE* f = fopen("fort.json", "r");
    // parse simple fort.json
    std::vector<int> xs, ys, zs, ts;
    char line[256];
    // read entire file into string
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::string s(sz, '\0');
    fread(&s[0], 1, sz, f);
    fclose(f);

    size_t pos = 0;
    while ((pos = s.find("\"x\":", pos)) != std::string::npos) {
        int x, y, z;
        char tbuf[16];
        sscanf(s.c_str() + pos, "\"x\": %d, \"y\": %d, \"z\": %d, \"type\": \"%15[^\"]\"", &x, &y, &z, tbuf);
        int t = (tbuf[0] == 'w') ? 1 : (tbuf[0] == 's' ? 2 : 3);
        xs.push_back(x); ys.push_back(y); zs.push_back(z); ts.push_back(t);
        pos += 4;
    }
    auto* ds = static_cast<SiegeDataset*>(create_dataset(1000, 999));
    double sc = evaluate_fort(ds, xs.size(), xs.data(), ys.data(), zs.data(), ts.data(), nullptr);
    printf("Mean score: %.3f\n", sc);
    diagnose(ds, xs.size(), xs.data(), ys.data(), zs.data(), ts.data());
    return 0;
}
