import sim


def sort_repair_order(blocks, priority_fn=None):
    # Ensure bottom-to-top per (x,y) column so a single repair walk can rebuild entire columns!
    # Within feasible z order, prioritize critical blocks first (z ascending, then priority).
    if priority_fn is None:
        return sorted(blocks, key=lambda b: (b["z"], abs(b["x"] - 11.5) + abs(b["y"] - 11.5)))
    return sorted(blocks, key=lambda b: (b["z"], priority_fn(b)))


def dedup(blocks):
    seen = {}
    out = []
    for b in blocks:
        k = (b["x"], b["y"], b["z"])
        if k not in seen:
            seen[k] = b
            out.append(b)
    return out


def make_box_8_15(wall_h=5, cap_h=5, wall_type="stone", cap_type="stone"):
    blocks = []
    for x in range(8, 16):
        for y in range(8, 16):
            if x in (8, 15) or y in (8, 15):
                for z in range(wall_h):
                    blocks.append({"x": x, "y": y, "z": z, "type": wall_type})
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, 2 + cap_h):
                blocks.append({"x": x, "y": y, "z": z, "type": cap_type})
    return sort_repair_order(dedup(blocks))


def make_iron_baseplate_fort(
    ram_rings=(4, 5),       # k -> ring (11-k)..(12+k), e.g. k=5 is 6..17, k=6 is 5..18, k=7 is 4..19
    ram_type="stone",
    shell_h=6,              # height of 4x4 shell 10..13 x 10..13 (z=1..shell_h)
    core_spire_h=8,         # height of 2x2 core spire (z=2..core_spire_h)
    roof6_z=None,           # optional 6x6 roof layers at 9..14 x 9..14 (supported on z=1 bridges + core)
    shell_fill="stone",
    base_type="iron",
    bridge_protect_h=3,     # protect z=1 iron bridges with stone above them so boulders don't break bridges!
):
    blocks = []

    # 1. Core spire (11..12, 11..12, z=2..core_spire_h)
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, core_spire_h + 1):
                if z < 10:
                    blocks.append({"x": x, "y": y, "z": z, "type": shell_fill})

    # 2. 4x4 tight shell around core (10..13 x 10..13, excluding core)
    # Needs z=1 baseplate supported from x=8,15 and y=8,15!
    # Support pillars at (8, 10..13), (15, 10..13), (10..13, 8), (10..13, 15)
    bridge_pillars_xy = []
    for u in range(10, 14):
        bridge_pillars_xy.extend([(8, u), (15, u), (u, 8), (u, 15)])
    bridge_mid_xy = []
    for u in range(10, 14):
        bridge_mid_xy.extend([(9, u), (14, u), (u, 9), (u, 14)])

    # Ground + z=1 pillars at 8/15 (repairable!)
    for (x, y) in bridge_pillars_xy:
        blocks.append({"x": x, "y": y, "z": 0, "type": "stone"})
        blocks.append({"x": x, "y": y, "z": 1, "type": base_type})
        for z in range(2, bridge_protect_h + 1):
            blocks.append({"x": x, "y": y, "z": z, "type": shell_fill})

    # Mid bridge at 9/14 (z=1 non-repairable -> IRON! Protected above by repairable stone!)
    for (x, y) in bridge_mid_xy:
        blocks.append({"x": x, "y": y, "z": 1, "type": base_type})
        for z in range(2, bridge_protect_h + 1):
            blocks.append({"x": x, "y": y, "z": z, "type": shell_fill})

    # Inner 4x4 ring (10..13 boundary): z=1 IRON baseplate, z=2..shell_h repairable fill!
    for x in range(10, 14):
        for y in range(10, 14):
            if x in (11, 12) and y in (11, 12):
                continue
            blocks.append({"x": x, "y": y, "z": 1, "type": base_type})
            for z in range(2, shell_h + 1):
                if z < 10:
                    blocks.append({"x": x, "y": y, "z": z, "type": shell_fill})

    if roof6_z:
        for x in range(9, 15):
            for y in range(9, 15):
                for z in roof6_z:
                    # Check if (9,9), (9,14), (14,9), (14,14) supported: (9,10) is dist=1 -> (9,9) is dist=2!
                    blocks.append({"x": x, "y": y, "z": z, "type": shell_fill})

    # 3. Outer z=0 ram barrier rings
    for lo in ram_rings:
        hi = 23 - lo
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    blocks.append({"x": x, "y": y, "z": 0, "type": ram_type})

    blocks = dedup(blocks)

    # Priority: repair core spire & inner 4x4 shell & bridge pillars FIRST, then ram rings!
    def prio(b):
        d = max(abs(b["x"] - 11.5), abs(b["y"] - 11.5))
        # Ensure z=0 ram rings are high priority too so rams don't one-shot core!
        if b["z"] == 0 and d >= 4.0:
            return (0, d)
        return (1, d)

    return sort_repair_order(blocks, prio)


def make_pure_repairable_tight(
    ram_rings=(4, 5, 6),
    ram_type="stone",
    core_spire_h=9,
    wall8_y=(9, 10, 11, 12, 13, 14),
    wall8_z=(0, 1, 2, 3, 4, 5),
    wall_type="stone",
    core_overhang4_h=6,     # 10..13 at z=2..h (supported directly from core z=2, no z=1 needed!)
):
    blocks = []
    # Core 2x2 spire (100% repairable!)
    for x in (11, 12):
        for y in (11, 12):
            for z in range(2, core_spire_h + 1):
                if z < 10:
                    blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

    # 4x4 cap at z=2 (iron baseplate supported by core!) + stone z=3..core_overhang4_h (repairable while z=2 stands!)
    if core_overhang4_h >= 2:
        for x in range(10, 14):
            for y in range(10, 14):
                if x in (11, 12) and y in (11, 12):
                    continue
                blocks.append({"x": x, "y": y, "z": 2, "type": "iron"})
                for z in range(3, core_overhang4_h + 1):
                    if z < 10:
                        blocks.append({"x": x, "y": y, "z": z, "type": "stone"})

    # Repairable walls at x=8,15 and y=8,15 to catch low side-boulders
    for u in wall8_y:
        for z in wall8_z:
            for (x, y) in [(8, u), (15, u), (u, 8), (u, 15)]:
                blocks.append({"x": x, "y": y, "z": z, "type": wall_type})

    # Outer z=0 ram rings
    for lo in ram_rings:
        hi = 23 - lo
        for x in range(lo, hi + 1):
            for y in range(lo, hi + 1):
                if x in (lo, hi) or y in (lo, hi):
                    blocks.append({"x": x, "y": y, "z": 0, "type": ram_type})

    return sort_repair_order(dedup(blocks))


if __name__ == "__main__":
    candidates = [
        ("Box 8..15 h=4 cap=4 stone", make_box_8_15(4, 4, "stone", "stone")),
        ("Box 8..15 h=5 cap=5 stone", make_box_8_15(5, 5, "stone", "stone")),
        ("Box 8..15 h=6 cap=6 stone", make_box_8_15(6, 6, "stone", "stone")),
        ("IronBase 4x4 ram=(4,5) sh=5 bp=3", make_iron_baseplate_fort((4, 5), "stone", 5, 7, None, "stone", "iron", 3)),
        ("IronBase 4x4 ram=(3,4,5) wood_ram sh=5", make_iron_baseplate_fort((2, 3, 4, 5), "wood", 5, 8, None, "stone", "iron", 3)),
        ("IronBase 4x4 ram=(4,5,6) stone sh=4 bp=2", make_iron_baseplate_fort((4, 5), "stone", 4, 7, None, "stone", "iron", 2)),
        ("PureRep wall8 z=0..4 + 4x4 z2-iron + ram(4,5)", make_pure_repairable_tight((4, 5), "stone", 8, (9,10,11,12,13,14), range(5), "stone", 6)),
        ("PureRep wall8 z=0..3 + 4x4 z2-iron + ram(3,4,5)w", make_pure_repairable_tight((2,3,4,5), "wood", 9, (8,9,10,11,12,13,14,15), range(4), "stone", 7)),
    ]

    for name, blks in candidates:
        code, msg, cost = sim.validate(blks)
        if code != 0:
            print(f"{name:48s} -> INVALID: {msg} (cost={cost})")
            continue
        st = sim.eval_fort(blks, n_sieges=1000, seed=42)
        print(
            f"{name:48s} | cost={cost:4d} | score={st.mean_score:5.2f}±{st.std_err:.2f} "
            f"| b_dmg={st.mean_boulder_core_dmg:5.0f} r_dmg={st.mean_ram_core_dmg:5.0f} "
            f"| left={st.mean_coins_left:5.1f} drop={st.mean_collapsed_blocks:4.1f} burn={st.mean_burned_blocks:4.1f}"
        )
