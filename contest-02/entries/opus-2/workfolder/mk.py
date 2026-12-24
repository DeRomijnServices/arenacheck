import json,sys
# json -> txt
T={"wood":1,"stone":2,"iron":3}
d=json.load(open(sys.argv[1]))["blocks"]
open(sys.argv[2],"w").write("\n".join("%d %d %d %d"%(b["x"],b["y"],b["z"],T[b["type"]]) for b in d))
