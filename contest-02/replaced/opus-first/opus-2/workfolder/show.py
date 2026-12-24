import sys
d=[tuple(map(int,l.split())) for l in open(sys.argv[1])]
g={c:(t,i) for i,(c,t) in enumerate(d)}
for z in range(10):
    if not any(c//576==z for c in g): continue
    print("z",z)
    for y in range(3,13): print(' '.join((".wsi"[g[z*576+y*24+x][0]]+"%03d"%g[z*576+y*24+x][1]) if z*576+y*24+x in g else '  . ' for x in range(3,21)))
