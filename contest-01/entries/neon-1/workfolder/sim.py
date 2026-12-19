import ctypes
import json
import os

LIB_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "libsim.so")
lib = ctypes.CDLL(LIB_PATH)

TYPE_MAP = {"wood": 1, "stone": 2, "iron": 3}
TYPE_INV = {1: "wood", 2: "stone", 3: "iron"}
COST_MAP = {"wood": 1, "stone": 3, "iron": 14}

class Block(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("z", ctypes.c_int),
        ("type", ctypes.c_int),
    ]

lib.generate_sieges.argtypes = [ctypes.c_int, ctypes.c_uint64]
lib.generate_sieges.restype = ctypes.c_void_p

lib.free_sieges.argtypes = [ctypes.c_void_p]
lib.free_sieges.restype = None

lib.validate_fort.argtypes = [ctypes.POINTER(Block), ctypes.c_int]
lib.validate_fort.restype = ctypes.c_int

lib.evaluate_fort.argtypes = [
    ctypes.c_void_p,
    ctypes.c_int,
    ctypes.POINTER(Block),
    ctypes.c_int,
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
    ctypes.POINTER(ctypes.c_int),
]
lib.evaluate_fort.restype = ctypes.c_double


def blocks_to_array(blocks):
    arr = (Block * len(blocks))()
    for i, b in enumerate(blocks):
        t = b["type"] if isinstance(b["type"], int) else TYPE_MAP[b["type"]]
        arr[i] = Block(b["x"], b["y"], b["z"], t)
    return arr


def save_fort(blocks, path="fort.json"):
    out = []
    for b in blocks:
        t = TYPE_INV[b["type"]] if isinstance(b["type"], int) else b["type"]
        out.append({"x": int(b["x"]), "y": int(b["y"]), "z": int(b["z"]), "type": t})
    with open(path, "w") as f:
        json.dump({"blocks": out}, f)


def load_fort(path="fort.json"):
    with open(path) as f:
        return json.load(f)["blocks"]


class Simulator:
    def __init__(self, nsieges=500, seed=42):
        self.nsieges = nsieges
        self.ptr = lib.generate_sieges(nsieges, seed)

    def __del__(self):
        if getattr(self, "ptr", None):
            lib.free_sieges(self.ptr)
            self.ptr = None

    def validate(self, blocks):
        arr = blocks_to_array(blocks)
        return lib.validate_fort(arr, len(blocks))

    def evaluate(self, blocks, return_details=False):
        arr = blocks_to_array(blocks)
        scores = (ctypes.c_int * self.nsieges)() if return_details else None
        bd = ctypes.c_int(0)
        rd = ctypes.c_int(0)
        avg = lib.evaluate_fort(
            self.ptr,
            self.nsieges,
            arr,
            len(blocks),
            scores,
            ctypes.byref(bd),
            ctypes.byref(rd),
        )
        if return_details:
            return avg, list(scores), bd.value, rd.value
        return avg, bd.value, rd.value
