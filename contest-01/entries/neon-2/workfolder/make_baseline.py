import json

# Simple baseline: 2 layers of stone around core (x=9..14, y=9..14, z=0..3) minus core
blocks = []
for z in range(4):
    for x in range(9, 15):
        for y in range(9, 15):
            if 11 <= x <= 12 and 11 <= y <= 12 and 0 <= z <= 1:
                continue
            blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

cost = len(blocks) * 3
print(f"Blocks: {len(blocks)}, Cost: {cost}, Repair budget: {1000 - cost}")
with open("fort.json", "w") as f:
    json.dump({"blocks": blocks}, f)
