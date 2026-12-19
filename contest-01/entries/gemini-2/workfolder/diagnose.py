from sim_py import Simulator, is_core
import math

# Let's test a wide variety of parametric architectures and check repair coin usage!
sim = Simulator(1000, seed=202)

def euclid_r(x, y):
    return math.hypot(x - 11.5, y - 11.5)

def cheb_r(x, y):
    return int(max(abs(x - 11.5), abs(y - 11.5)) + 0.5)

# Let's test:
# 1. Varying initial cost (spend 200, 300, 400, 500, 600, 700, 800, 900, 1000!)
# 2. Iron vs Stone vs Wood-Stone 3D checkerboard in the dome!
# 3. Ground ram defenses of varying radius and density!

results = []

for dr in [2.3, 2.8, 3.3, 3.8, 4.3, 4.8]:
    for mz in [2.5, 3.2, 4.0, 4.8]:
        for mat in ["stone", "iron_inner_stone", "3d_checker_skin", "wood_core_stone_skin"]:
            for ram_r in [0, 5, 7, 9, 11]:
                for ram_type in ["checker_wood", "full_wood_inner_checker", "stone_r4_checker"]:
                    if ram_r == 0 and ram_type != "checker_wood":
                        continue
                    cell_map = {}
                    # Ground ram defense (note: skip r=12 i.e. x=0,23 or y=0,23!)
                    for x in range(1, 23):
                        for y in range(1, 23):
                            if is_core(x, y, 0): continue
                            cr = cheb_r(x, y)
                            if cr > ram_r: continue
                            if ram_type == "checker_wood":
                                if (x + y) % 2 == 0:
                                    cell_map[(x, y, 0)] = 1
                            elif ram_type == "full_wood_inner_checker":
                                if cr >= 6:
                                    cell_map[(x, y, 0)] = 1
                                elif (x + y) % 2 == 0:
                                    cell_map[(x, y, 0)] = 1
                            elif ram_type == "stone_r4_checker":
                                if cr <= 4:
                                    cell_map[(x, y, 0)] = 2
                                elif (x + y) % 2 == 0:
                                    cell_map[(x, y, 0)] = 1

                    # Dome
                    dome_cells = set()
                    for x in range(24):
                        for y in range(24):
                            for z in range(10):
                                if is_core(x, y, z): continue
                                r = euclid_r(x, y)
                                dz = max(0.0, z - 0.8)
                                if (r / dr) ** 2 + (dz / mz) ** 2 <= 1.0:
                                    dome_cells.add((x, y, z))

                    for (x, y, z) in dome_cells:
                        r = euclid_r(x, y)
                        is_skin = any(
                            (x+dx, y+dy, z+dz) not in dome_cells and not is_core(x+dx, y+dy, z+dz)
                            for dx, dy, dz in [(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1)]
                        )
                        if mat == "stone":
                            cell_map[(x, y, z)] = 2
                        elif mat == "iron_inner_stone":
                            if (z == 0 and cheb_r(x, y) == 2 and (x in (11,12) or y in (11,12))) or (z == 2 and cheb_r(x, y) == 1):
                                cell_map[(x, y, z)] = 3
                            else:
                                cell_map[(x, y, z)] = 2
                        elif mat == "3d_checker_skin":
                            if is_skin:
                                cell_map[(x, y, z)] = 2
                            else:
                                cell_map[(x, y, z)] = 2 if (x + y + z) % 2 == 0 else 1
                        elif mat == "wood_core_stone_skin":
                            if is_skin:
                                cell_map[(x, y, z)] = 2
                            else:
                                cell_map[(x, y, z)] = 1

                    blocks = [(x, y, z, t) for (x, y, z), t in cell_map.items()]
                    cost = sum({1:1, 2:3, 3:14}[b[3]] for b in blocks)
                    if cost > 1000:
                        continue
                    blocks.sort(key=lambda b: (euclid_r(b[0], b[1]), b[2]))
                    sc = sim.eval_blocks(blocks)
                    results.append((sc, cost, f"dr={dr} mz={mz} mat={mat} rr={ram_r} rt={ram_type}"))

results.sort(key=lambda x: -x[0])
print(f"Evaluated {len(results)} valid designs:")
for sc, co, desc in results[:25]:
    print(f"score={sc:6.3f} | cost={co:4d} (rep={1000-co:4d}) | {desc}")
