import ctypes
import json
import os
import pathlib

_lib_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "libsim.dylib")
lib = ctypes.CDLL(_lib_path)

lib.build_bridge.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_char_p),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_char_p),
    ctypes.POINTER(ctypes.c_char_p),
    ctypes.POINTER(ctypes.c_int),
]
lib.build_bridge.restype = ctypes.c_void_p

lib.free_bridge.argtypes = [ctypes.c_void_p]
lib.free_bridge.restype = None

lib.is_bridge_valid.argtypes = [ctypes.c_void_p]
lib.is_bridge_valid.restype = ctypes.c_int

lib.get_bridge_error.argtypes = [ctypes.c_void_p]
lib.get_bridge_error.restype = ctypes.c_char_p

lib.get_bridge_cost.argtypes = [ctypes.c_void_p]
lib.get_bridge_cost.restype = ctypes.c_double

lib.eval_at_weight_detailed.argtypes = [
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
]
lib.eval_at_weight_detailed.restype = ctypes.c_double

lib.simulate_contest.argtypes = [
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
lib.simulate_contest.restype = ctypes.c_int

MAT_MAP = {"wood": 0, "steel": 1, "cable": 2}


def make_c_bridge(design):
    joints = design["joints"]
    beams = design["beams"]
    nj = len(joints)
    nb = len(beams)

    j_names = (ctypes.c_char_p * nj)()
    j_x = (ctypes.c_double * nj)()
    j_y = (ctypes.c_double * nj)()
    for idx, (nm, (x, y)) in enumerate(joints.items()):
        j_names[idx] = nm.encode("ascii")
        j_x[idx] = float(x)
        j_y[idx] = float(y)

    b_j1 = (ctypes.c_char_p * nb)()
    b_j2 = (ctypes.c_char_p * nb)()
    b_mat = (ctypes.c_int * nb)()
    for idx, (u, v, m) in enumerate(beams):
        b_j1[idx] = u.encode("ascii")
        b_j2[idx] = v.encode("ascii")
        b_mat[idx] = MAT_MAP.get(m, -1)

    ptr = lib.build_bridge(nj, j_names, j_x, j_y, nb, b_j1, b_j2, b_mat)
    return ptr


def evaluate_design(design, exact=False):
    ptr = make_c_bridge(design)
    try:
        if not lib.is_bridge_valid(ptr):
            err = lib.get_bridge_error(ptr).decode("utf-8", errors="replace")
            return {"valid": False, "error": err, "score": 0, "cost": 9999.0}
        cost = lib.get_bridge_cost(ptr)
        broken_arr = (ctypes.c_int * 200)()
        n_broken = ctypes.c_int(0)
        reason = ctypes.c_int(0)
        score = lib.simulate_contest(ptr, 1 if exact else 0, broken_arr, ctypes.byref(n_broken), ctypes.byref(reason))
        nb_val = min(200, n_broken.value)
        broken_list = [broken_arr[i] for i in range(nb_val)]
        return {
            "valid": True,
            "score": score,
            "cost": cost,
            "broken": broken_list,
            "reason": reason.value, # 2=disp>1m, 3=track_broke
        }
    finally:
        lib.free_bridge(ptr)


def detail_at_weight(design, W):
    ptr = make_c_bridge(design)
    try:
        if not lib.is_bridge_valid(ptr):
            err = lib.get_bridge_error(ptr).decode("utf-8", errors="replace")
            return {"valid": False, "error": err}
        cost = lib.get_bridge_cost(ptr)
        M = 12 + len(design["beams"])
        ratios = (ctypes.c_double * M)()
        forces = (ctypes.c_double * M)()
        max_s = ctypes.c_double(0.0)
        max_d = ctypes.c_double(0.0)
        ov = lib.eval_at_weight_detailed(ptr, int(W), ctypes.byref(max_s), ctypes.byref(max_d), ratios, forces)
        return {
            "valid": True,
            "cost": cost,
            "overall": ov,
            "max_stress": max_s.value,
            "max_disp": max_d.value,
            "track_ratios": [ratios[i] for i in range(12)],
            "track_forces": [forces[i] for i in range(12)],
            "beam_ratios": [ratios[12 + i] for i in range(len(design["beams"]))],
            "beam_forces": [forces[12 + i] for i in range(len(design["beams"]))],
        }
    finally:
        lib.free_bridge(ptr)


def save_design(design, path="bridge.json"):
    # Round all coordinates explicitly to 1 decimal place
    clean_joints = {}
    for k, (x, y) in design["joints"].items():
        rx = round(float(x), 1)
        ry = round(float(y), 1)
        if rx == 0.0: rx = 0.0
        if ry == 0.0: ry = 0.0
        clean_joints[k] = [rx, ry]
    out = {"joints": clean_joints, "beams": design["beams"]}
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(out, f, separators=(",", ":"))
    os.replace(tmp, path)
