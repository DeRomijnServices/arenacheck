import json,sys
b=json.load(open(sys.argv[1]))['blocks']
g={(q['x'],q['y'],q['z']):q['type'][0] for q in b}
zs=sorted({k[2] for k in g})
for i in range(0,len(zs),4):
  print('   '.join('z=%-22d'%z for z in zs[i:i+4]))
  for y in range(24):print('   '.join(''.join(g.get((x,y,z),'#' if x in(11,12) and y in(11,12) and z<2 else '.') for x in range(24)) for z in zs[i:i+4]))
