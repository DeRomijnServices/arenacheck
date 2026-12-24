import json
import sim

with open("fort.json") as f:
    blocks = json.load(f)["blocks"]

fort = sim.CompiledFort(blocks)
print(f"Fort blocks={len(blocks)}, cost={fort.cost}, reserve={1000 - fort.cost}")

# Trace 20 sieges in detail: how much repair money spent per wave, how many blocks lost to collapse, how many z=1 cantilevers die!
sieges = [sim.generate_siege(4000 + i) for i in range(50)]

wave_repairs = [0] * 20
wave_collapses = [0] * 20
z1_breaks = [0] * 20
scores = []

for siege in sieges:
    grid_t = [0] * 5760
    grid_hp = [0] * 5760
    for u, tid, h in zip(fort.order_idx, fort.order_type, fort.order_hp):
        grid_t[u] = tid
        grid_hp[u] = h
    coins = 1000 - fort.cost
    core_hp = 100
    survived = 40
    for w, (shots, rams) in enumerate(siege):
        for stype, dmg_base, path in shots:
            if stype == 0:
                dmg = dmg_base
                for u in path:
                    if u == -1:
                        core_hp -= dmg
                        break
                    if u in fort.all_cells and grid_t[u] != 0:
                        if grid_hp[u] > dmg:
                            grid_hp[u] -= dmg
                            break
                        else:
                            dmg -= grid_hp[u]
                            if (u // 576) == 1:
                                z1_breaks[min(w, 19)] += 1
                            grid_t[u] = 0
                            grid_hp[u] = 0
                            col = fort.check_support(grid_t, grid_hp)
                            wave_collapses[min(w, 19)] += col
                            if dmg == 0:
                                break
                if core_hp <= 0:
                    survived = w
                    break
            else:
                for u in path:
                    if u == -1: break
                    if u in fort.all_cells and grid_t[u] != 0:
                        if grid_t[u] == 1:
                            q = [u]
                            grid_t[u] = 0; grid_hp[u] = 0
                            head = 0
                            while head < len(q):
                                cur = q[head]; head += 1
                                if len(q) >= 8: continue
                                for nv in sim.FIRE_NEIGH[cur]:
                                    if grid_t[nv] == 1:
                                        grid_t[nv] = 0; grid_hp[nv] = 0
                                        q.append(nv)
                                        if len(q) >= 8: break
                            wave_collapses[min(w, 19)] += fort.check_support(grid_t, grid_hp)
                        break
        if core_hp <= 0:
            break
        for r_dmg, path in rams:
            dmg = r_dmg
            for u in path:
                if u == -1:
                    core_hp -= dmg
                    break
                if u in fort.all_cells and grid_t[u] != 0:
                    if grid_hp[u] > dmg:
                        grid_hp[u] -= dmg
                        break
                    else:
                        dmg -= grid_hp[u]
                        grid_t[u] = 0; grid_hp[u] = 0
                        wave_collapses[min(w, 19)] += fort.check_support(grid_t, grid_hp)
                        if dmg == 0: break
            if core_hp <= 0:
                survived = w
                break
        if core_hp <= 0:
            break
        c_before = coins
        for u, tid, c, h, bel in zip(fort.order_idx, fort.order_type, fort.order_cost, fort.order_hp, fort.order_below):
            if grid_t[u] == 0 and coins >= c:
                if bel == -2 or grid_t[bel] != 0:
                    coins -= c
                    grid_t[u] = tid
                    grid_hp[u] = h
        wave_repairs[min(w, 19)] += (c_before - coins)
    scores.append(survived)

print(f"Mean score over 50: {sum(scores)/len(scores):.2f}")
for w in range(13):
    print(f"Wave {w+1:2d}: avg_repair_spent={wave_repairs[w]/50:5.1f}, avg_collapsed_blocks={wave_collapses[w]/50:4.2f}, avg_z1_breaks={z1_breaks[w]/50:4.2f}")
