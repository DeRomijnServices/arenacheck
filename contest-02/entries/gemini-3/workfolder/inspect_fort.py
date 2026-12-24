import json, sys

path = sys.argv[1] if len(sys.argv) > 1 else "fort.json"
with open(path) as f:
    blocks = json.load(f)["blocks"]

grid = {}
counts = {"wood": 0, "stone": 0, "iron": 0}
for b in blocks:
    grid[(b["x"], b["y"], b["z"])] = b["type"][0].upper()
    counts[b["type"]] += 1

cost = counts["wood"] * 1 + counts["stone"] * 3 + counts["iron"] * 14
print(f"{path}: total={len(blocks)} blocks, cost={cost}, counts={counts}")
for z in range(10):
    layer_cnt = sum(1 for (x, y, zz) in grid if zz == z)
    if layer_cnt == 0:
        continue
    print(f"\n--- z = {z} ({layer_cnt} blocks) ---")
    for y in range(24):
        row = ""
        for x in range(24):
            if (x in (11, 12)) and (y in (11, 12)) and (z in (0, 1)):
                row += "C"
            elif (x, y, z) in grid:
                row += grid[(x, y, z)]
            elif z == 0 and 9 <= x <= 14 and 9 <= y <= 14:
                row += ","
            else:
                row += "."
        if any(c in row for c in "WSIC"):
            print(f"y={y:2d} {row}")
