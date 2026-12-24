import json

def ring_of(x, y):
    return max(abs(2 * x - 23), abs(2 * y - 23)) // 2

def min_d_of(x, y):
    return min(abs(2 * x - 23), abs(2 * y - 23)) // 2

cell = [[[0]*10 for _ in range(24)] for _ in range(24)]
h0, h1, h2, h3 = 4, 4, 3, 2

for z in range(2, h0 + 1):
    for x in (11, 12):
        for y in (11, 12):
            cell[x][y][z] = 2

for x in range(10, 14):
    for y in range(10, 14):
        if ring_of(x, y) == 1:
            for z in range(1, h1 + 1):
                cell[x][y][z] = 2

for x in range(9, 15):
    for y in range(9, 15):
        if ring_of(x, y) == 2 and min_d_of(x, y) <= 1:
            for z in range(1, h2 + 1):
                cell[x][y][z] = 2

for x in range(8, 16):
    for y in range(8, 16):
        if ring_of(x, y) == 3:
            cell[x][y][0] = 2
            if min_d_of(x, y) <= 1:
                for z in range(1, h3 + 1):
                    cell[x][y][z] = 2

for r in range(4, 11):
    for x in range(24):
        for y in range(24):
            if ring_of(x, y) == r:
                md = min_d_of(x, y)
                if r == 4:
                    cell[x][y][0] = 2
                elif r == 5:
                    cell[x][y][0] = 2 if (x + y) % 2 == 0 else 1
                elif md <= (13 - r):
                    if (x + y) % 2 == 0:
                        cell[x][y][0] = 1

blocks = []
names = {1: "wood", 2: "stone", 3: "iron"}
def push_col(x, y, z0, z1):
    for z in range(z0, z1 + 1):
        if cell[x][y][z] != 0:
            blocks.append({"x": x, "y": y, "z": z, "type": names[cell[x][y][z]]})
            cell[x][y][z] = 0

for x in (11, 12):
    for y in (11, 12):
        push_col(x, y, 2, 9)
for x in range(10, 14):
    for y in range(10, 14):
        if ring_of(x, y) == 1: push_col(x, y, 1, 9)
for x in range(8, 16):
    for y in range(8, 16):
        if ring_of(x, y) == 3: push_col(x, y, 0, 9)
for x in range(9, 15):
    for y in range(9, 15):
        if ring_of(x, y) == 2: push_col(x, y, 1, 9)
for r in range(4, 11):
    for x in range(24):
        for y in range(24):
            if ring_of(x, y) == r: push_col(x, y, 0, 9)

with open("fort.json", "w") as f:
    json.dump({"blocks": blocks}, f)
