import json
from collections import deque

COSTS = {"wood": 1, "stone": 3, "iron": 14}

def verify(path="fort.json"):
    with open(path) as f:
        obj = json.load(f)
    assert isinstance(obj, dict) and "blocks" in obj and isinstance(obj["blocks"], list), "Bad top-level JSON"
    blocks = obj["blocks"]
    seen = set()
    cost = 0
    for i, b in enumerate(blocks):
        assert set(b.keys()) == {"x", "y", "z", "type"}, f"Bad keys at {i}: {b}"
        x, y, z, t = b["x"], b["y"], b["z"], b["type"]
        assert all(isinstance(v, int) and not isinstance(v, bool) for v in (x, y, z)), f"Non-int coord at {i}"
        assert 0 <= x <= 23 and 0 <= y <= 23 and 0 <= z <= 9, f"Out of bounds at {i}: {b}"
        assert not (x in (11, 12) and y in (11, 12) and z in (0, 1)), f"Inside core at {i}: {b}"
        assert t in COSTS, f"Unknown type at {i}: {t}"
        assert (x, y, z) not in seen, f"Duplicate cell at {i}: {(x,y,z)}"
        seen.add((x, y, z))
        cost += COSTS[t]
    assert cost <= 1000, f"Over budget: {cost}"

    # 0-1 BFS support check
    dist = {}
    dq = deque()
    for (x, y, z) in seen:
        if z == 0 or (z == 2 and x in (11, 12) and y in (11, 12)):
            dist[(x, y, z)] = 0
            dq.appendleft((x, y, z))
    while dq:
        x, y, z = dq.popleft()
        d = dist[(x, y, z)]
        if (x, y, z + 1) in seen and dist.get((x, y, z + 1), 99) > d:
            dist[(x, y, z + 1)] = d
            dq.appendleft((x, y, z + 1))
        if d < 2:
            for nx, ny in ((x+1,y), (x-1,y), (x,y+1), (x,y-1)):
                if (nx, ny, z) in seen and dist.get((nx, ny, z), 99) > d + 1:
                    dist[(nx, ny, z)] = d + 1
                    dq.append((nx, ny, z))
    unsupported = [c for c in seen if dist.get(c, 99) > 2]
    assert not unsupported, f"Unsupported blocks: {unsupported[:5]}"

    by_type = {t: sum(1 for b in blocks if b["type"] == t) for t in COSTS}
    max_z = max(b["z"] for b in blocks)
    print(f"STRICT VERIFY OK: {path} | n={len(blocks)}, cost={cost}/1000 (repair={1000-cost}), types={by_type}, max_z={max_z}")

if __name__ == "__main__":
    verify("fort.json")
