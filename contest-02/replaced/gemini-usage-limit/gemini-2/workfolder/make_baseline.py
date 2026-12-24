import json
import sim

def build_baseline():
    blocks = []
    # 1. Tower on top of core (x in 11..12, y in 11..12, z in 2..6): stone
    for z in range(2, 7):
        for x in (11, 12):
            for y in (11, 12):
                blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

    # 2. Ground + wall rings at radius 8..15 (perimeter of 8..15), z=0..4: stone
    for z in range(0, 5):
        for x in range(8, 16):
            for y in range(8, 16):
                if x in (8, 15) or y in (8, 15):
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

    # 3. Extra ram rings at z=0 for perimeter of 6..17 and 7..16: stone
    for r_lo, r_hi in [(7, 16), (6, 17), (5, 18)]:
        for x in range(r_lo, r_hi + 1):
            for y in range(r_lo, r_hi + 1):
                if x in (r_lo, r_hi) or y in (r_lo, r_hi):
                    blocks.append({"x": x, "y": y, "z": 0, "type": "stone"})

    return {"blocks": blocks}

if __name__ == "__main__":
    fort = build_baseline()
    ok, msg, cost = sim.validate_fort(fort)
    print(f"Valid: {ok}, msg: {msg}, initial cost: {cost}, repair budget: {1000 - cost}")
    assert ok, msg
    with open("fort.json", "w") as f:
        json.dump(fort, f)

    sieges = [sim.generate_siege(2000 + i) for i in range(100)]
    specs = sim.prepare_specs(fort)
    scores = []
    causes = {}
    for s in sieges:
        sc, det = sim.simulate_siege(specs, s, return_details=True)
        scores.append(sc)
        causes[det[0]] = causes.get(det[0], 0) + 1
    avg = sum(scores) / len(scores)
    se = (sum((x - avg) ** 2 for x in scores) / (len(scores) * (len(scores) - 1))) ** 0.5
    print(f"Local 100-siege avg: {avg:.2f} +/- {se:.2f}, causes: {causes}")
