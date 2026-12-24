import json,sys
d=json.load(open(sys.argv[1]))["blocks"]
g={(b["x"],b["y"],b["z"]):b["type"][0] for b in d}
for z in range(10):
  if any(k[2]==z for k in g):
    print("z",z)
    for y in range(24):
      r="".join(g.get((x,y,z),".") for x in range(24))
      if r.strip("."):print("%2d "%y+r)
