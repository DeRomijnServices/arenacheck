import json,sys
N=dict(wood=1,stone=2,iron=3)
for b in json.load(open(sys.argv[1]))["blocks"]: print(b["x"]-12,b["y"]-12,b["z"],N[b["type"]])
