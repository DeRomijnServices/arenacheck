import json,sys
d=json.load(open('best.json'))
def r(x,y): return max(9-x,x-14,0)+max(9-y,y-14,0)
for R in range(5,5+int(sys.argv[1])):
    d['blocks']+=[{'x':x,'y':y,'z':0,'type':'wood'} for x in range(24) for y in range(24) if r(x,y)==R]
json.dump(d,open('fort.json','w'))
