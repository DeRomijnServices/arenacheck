import ctypes
import json
import math
import os

FIXED_NAMES = ["T0", "T12", "L1", "R1", "L2", "R2", "LB", "RB"]
TRACK_FREE_NAMES = [f"T{k}" for k in range(1, 12)]
BUILTIN_NAMES = FIXED_NAMES + TRACK_FREE_NAMES
BUILTIN_INDEX = {name: idx for idx, name in enumerate(BUILTIN_NAMES)}

FIXED_COORDS = {
    "T0": (0.0, 0.0), "T12": (48.0, 0.0),
    "L1": (0.0, -4.0), "R1": (48.0, -4.0),
    "L2": (0.0, -8.0), "R2": (48.0, -8.0),
    "LB": (-12.0, 0.0), "RB": (60.0, 0.0),
}
for k in range(1, 12):
    FIXED_COORDS[f"T{k}"] = (4.0 * k, 0.0)

MAT_TO_ID = {"wood": 1, "steel": 2, "cable": 3}
ID_TO_MAT = {1: "wood", 2: "steel", 3: "cable"}


class EvalResult(ctypes.Structure):
    _fields_ = [
        ("valid", ctypes.c_int),
        ("error_code", ctypes.c_int),
        ("cost", ctypes.c_double),
        ("score", ctypes.c_int),
        ("continuous_first_fail", ctypes.c_double),
        ("num_broken", ctypes.c_int),
        ("first_broken", ctypes.c_int),
        ("max_disp_at_pass", ctypes.c_double),
        ("max_ratio_at_pass", ctypes.c_double),
        ("fail_mode", ctypes.c_int),
        ("fail_p", ctypes.c_int),
    ]


_lib = ctypes.CDLL(os.path.abspath("libsim.dylib"))
_lib.evaluate_bridge.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_double),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(EvalResult),
]
_lib.evaluate_bridge.restype = None

_lib.inspect_forces_at_W.argtypes = [
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_double),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
    ctypes.POINTER(ctypes.c_double),
]
_lib.inspect_forces_at_W.restype = None


def compile_design(design):
    joints = design["joints"]
    beams = design["beams"]
    user_names = list(joints.keys())
    name_to_idx = dict(BUILTIN_INDEX)
    n_user = len(user_names)
    xy_arr = (ctypes.c_double * (2 * max(1, n_user)))()
    for i, name in enumerate(user_names):
        if name in name_to_idx:
            raise ValueError(f"Duplicate/reserved joint name {name}")
        name_to_idx[name] = 19 + i
        x, y = joints[name]
        xy_arr[2 * i] = round(float(x), 1)
        xy_arr[2 * i + 1] = round(float(y), 1)

    n_beams = len(beams)
    b_arr = (ctypes.c_int * (3 * max(1, n_beams)))()
    for i, (u, v, mat) in enumerate(beams):
        b_arr[3 * i] = name_to_idx[u]
        b_arr[3 * i + 1] = name_to_idx[v]
        b_arr[3 * i + 2] = MAT_TO_ID[mat]
    return n_user, xy_arr, n_beams, b_arr


def eval_design(design, fast=False, max_train=2000):
    n_user, xy_arr, n_beams, b_arr = compile_design(design)
    broken_arr = (ctypes.c_int * 150)()
    res = EvalResult()
    _lib.evaluate_bridge(
        n_user, xy_arr, n_beams, b_arr, max_train, 1 if fast else 0, broken_arr, ctypes.byref(res)
    )
    broken_list = [broken_arr[i] for i in range(min(150, res.num_broken))]
    return res, broken_list


def inspect_design(design, W_target):
    n_user, xy_arr, n_beams, b_arr = compile_design(design)
    tot = 12 + n_beams
    pull = (ctypes.c_double * tot)()
    push = (ctypes.c_double * tot)()
    ratio = (ctypes.c_double * tot)()
    max_disp = ctypes.c_double()
    _lib.inspect_forces_at_W(
        n_user, xy_arr, n_beams, b_arr, W_target, pull, push, ratio, ctypes.byref(max_disp)
    )
    return list(pull), list(push), list(ratio), max_disp.value


def save_design(design, path="bridge.json"):
    clean_joints = {}
    for k, (x, y) in design["joints"].items():
        clean_joints[k] = [round(float(x), 1), round(float(y), 1)]
    out = {"joints": clean_joints, "beams": design["beams"]}
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(out, f, separators=(",", ":"))
    os.replace(tmp, path)
