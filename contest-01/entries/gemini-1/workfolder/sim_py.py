import ctypes
import json
import math
import time

TYPE_TO_INT = {"wood": 1, "stone": 2, "iron": 3}
INT_TO_TYPE = {1: "wood", 2: "stone", 3: "iron"}
COST = {"wood": 1, "stone": 3, "iron": 14}

class BlockSpec(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_uint8),
        ("y", ctypes.c_uint8),
        ("z", ctypes.c_uint8),
        ("type", ctypes.c_uint8),
    ]

class DiagStats(ctypes.Structure):
    _fields_ = [
        ("mean_waves", ctypes.c_double),
        ("se_waves", ctypes.c_double),
        ("mean_coins_left", ctypes.c_double),
        ("ram_deaths", ctypes.c_int),
        ("boulder_deaths", ctypes.c_int),
        ("survived_all", ctypes.c_int),
        ("out_of_coins", ctypes.c_int),
    ]

lib = ctypes.CDLL("./libsim.dylib")
lib.create_bank.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.create_bank.restype = ctypes.c_void_p
lib.free_bank.argtypes = [ctypes.c_void_p]
lib.free_bank.restype = None
lib.validate_fort.argtypes = [ctypes.POINTER(BlockSpec), ctypes.c_int]
lib.validate_fort.restype = ctypes.c_int
lib.evaluate_fort.argtypes = [
    ctypes.c_void_p,
    ctypes.POINTER(BlockSpec),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
]
lib.evaluate_fort.restype = ctypes.c_double
lib.evaluate_fort_diag.argtypes = [
    ctypes.c_void_p,
    ctypes.POINTER(BlockSpec),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(DiagStats),
]
lib.evaluate_fort_diag.restype = ctypes.c_double

def blocks_to_c(blocks):
    n = len(blocks)
    arr = (BlockSpec * n)()
    for i, b in enumerate(blocks):
        arr[i].x = b["x"]
        arr[i].y = b["y"]
        arr[i].z = b["z"]
        arr[i].type = TYPE_TO_INT[b["type"]]
    return arr, n

def validate(blocks):
    arr, n = blocks_to_c(blocks)
    return lib.validate_fort(arr, n)

def fort_cost(blocks):
    return sum(COST[b["type"]] for b in blocks)

def evaluate_diag(bank, blocks, with_scores=False, num_sieges=2000):
    arr, n = blocks_to_c(blocks)
    diag = DiagStats()
    if with_scores:
        scores = (ctypes.c_int * num_sieges)()
        lib.evaluate_fort_diag(bank, arr, n, scores, ctypes.byref(diag))
        return diag, list(scores)
    else:
        lib.evaluate_fort_diag(bank, arr, n, None, ctypes.byref(diag))
        return diag

def save_fort(blocks, path="fort.json"):
    err = validate(blocks)
    assert err == 0, f"Invalid fort error code: {err}"
    with open(path, "w") as f:
        json.dump({"blocks": blocks}, f)
