import json
blocks=[]
def add(x,y,z,t='stone'):
    if not (11<=x<=12 and 11<=y<=12 and z<=1): blocks.append({'x':x,'y':y,'z':z,'type':t})
for x in range(8,16):
    for y in range(8,16): add(x,y,0,'iron' if 10<=x<=13 and 10<=y<=13 else 'stone')
for z in range(1,6):
    for x in range(9,15):
        for y in range(9,15): add(x,y,z)
json.dump({'blocks':blocks},open('fort.json','w'))
print(len(blocks),sum({'wood':1,'stone':3,'iron':14}[b['type']] for b in blocks))
