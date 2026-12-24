import json

blocks = []

# 1. Top of core (r=0): z=2..4 stone
for z in [2, 3, 4]:
    for x in [11, 12]:
        for y in [11, 12]:
            blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

# 2. Inner repairable ring r=3 ( perimeter of 8..15 ): z=0..6 stone
# Wait: let's check cost! 28 cells * 7 heights * 3 = 588 coins!
for z in range(0, 6):
    for x in range(8, 16):
        for y in range(8, 16):
            if x in (8, 15) or y in (8, 15):
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

# 3. Ground ram barrier at z=0 on r=4 (7..16 perimeter, 36 cells) and r=5 (6..17 perimeter, 44 cells) in wood checkerboard or stone
for r_lo, r_hi in [(7, 16), (6, 17)]:
    for x in range(r_lo, r_hi + 1):
        for y in range(r_lo, r_hi + 1):
            if x in (r_lo, r_hi) or y in (r_lo, r_hi):
                t = "stone" if (x + y) % 2 == 0 else "wood"
                blocks.append({"x": x, "y": y, "z": 0, "type": t})

cost = sum(1 if b["type"] == "wood" else 3 if b["type"] == "stone" else 14 for b in blocks)
print(f"Generated {len(blocks)} blocks, cost={cost}")
with open("fort.json", "w") as f:
    json.dump({"blocks": blocks}, f)
