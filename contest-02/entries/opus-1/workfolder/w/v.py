import json,sys
b=json.load(open(sys.argv[1]))['blocks'];d={(q['x'],q['y'],q['z']):q['type'][0] for q in b}
from collections import Counter
print(Counter((q['z'],q['type']) for q in b))
for z0 in (0,5):
  for y in range(4,20):print('  '.join(''.join({'w':'w','s':'S','i':'I'}.get(d.get((x,y,z)),'.') for x in range(4,20)) for z in range(z0,z0+5)))
  print()
print(' '.join(f"{q['type'][0]}{q['z']}" for q in b))
