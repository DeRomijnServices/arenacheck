import json,sys
blocks=[]
def add(x,y,z,t='stone'):
    if 0<=x<24 and 0<=y<24 and 0<=z<10 and not (11<=x<=12 and 11<=y<=12 and z<=1) and (x,y,z) not in {(b['x'],b['y'],b['z']) for b in blocks}:
        blocks.append({'x':x,'y':y,'z':z,'type':t})
mode=sys.argv[1] if len(sys.argv)>1 else 'a'
if mode=='a':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(8,16):
        for y in range(8,16): add(x,y,0)
    for z in range(1,5):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
elif mode=='b':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for z in range(6):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
elif mode=='c':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(1,23):
        for y in range(1,23):
            if x in (1,22) or y in (1,22): add(x,y,0)
    for z in range(4):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
elif mode=='d':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(8,16):
        for y in range(8,16): add(x,y,0)
    for z in range(1,3):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
elif mode=='e':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(8,16):
        for y in range(8,16): add(x,y,0)
    for z in range(1,4):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
elif mode=='f':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(7,17):
        for y in range(7,17): add(x,y,0)
    for z in range(1,3):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
elif mode=='g':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(8,16):
        for y in range(8,16): add(x,y,0)
    for z in range(1,3):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z)
    for x in range(5,19):
        for y in range(5,19):
            if not (7<=x<=16 and 7<=y<=16): add(x,y,0,'wood')
elif mode=='h':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(7,17):
        for y in range(7,17): add(x,y,0)
    for z in range(1,6):
        for x in range(10,14):
            for y in range(10,14): add(x,y,z)
elif mode=='i':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(7,17):
        for y in range(7,17): add(x,y,0)
    for x in range(9,15):
        for y in range(9,15): add(x,y,1)
    for z in range(2,5):
        for x in range(9,15):
            for y in range(9,15): add(x,y,z,'wood')
    for x in range(9,15):
        for y in range(9,15): add(x,y,5)
elif mode=='j':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(7,17):
        for y in range(7,17): add(x,y,0)
    for x in range(5,19):
        for y in range(5,19):
            if not (7<=x<=16 and 7<=y<=16): add(x,y,0,'wood')
    for z in range(1,6):
        for x in range(10,14):
            for y in range(10,14): add(x,y,z)
elif mode=='k':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(6,18):
        for y in range(6,18): add(x,y,0)
    for z in range(1,5):
        for x in range(10,14):
            for y in range(10,14): add(x,y,z)
elif mode=='m':
    for x in range(24):
        for y in range(24):
            if x in (0,23) or y in (0,23): add(x,y,0)
    for x in range(7,17):
        for y in range(7,17): add(x,y,0)
    for x in range(10,14):
        for y in range(10,14): add(x,y,1)
    for z in range(2,10):
        for x in range(11,13):
            for y in range(11,13): add(x,y,z)
# sort ground first, then upwards; stable xy order
blocks.sort(key=lambda b:(b['z'],b['y'],b['x']))
json.dump({'blocks':blocks},open('fort.json','w'))
cost=sum({'wood':1,'stone':3,'iron':14}[b['type']] for b in blocks)
print(mode,len(blocks),cost,1000-cost)
