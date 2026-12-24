import json,sys
def gen(ram_rings=(8,7,6,5), wallH=3, towerTop=7, ovl=(2,3), ov2=(2,3), z1=False, towerType='stone', ovType='stone', wallType='stone'):
    B={}
    def add(x,y,z,t):
        if (x,y,z) not in B: B[(x,y,z)]=t
    def ring(r):
        lo,hi=r,23-r
        return [(x,y) for x in range(lo,hi+1) for y in range(lo,hi+1) if x in(lo,hi) or y in(lo,hi)]
    for r in ram_rings:
        for (x,y) in ring(r): add(x,y,0,'stone')
    for z in range(1,wallH):
        for (x,y) in ring(8): add(x,y,z,wallType)
    if z1:
        for (x,y) in ring(9)+ring(10): add(x,y,1,z1)
    for z in range(2,towerTop+1):
        for x in (11,12):
            for y in (11,12): add(x,y,z,towerType)
    one=[(10,11),(10,12),(13,11),(13,12),(11,10),(12,10),(11,13),(12,13)]
    two=[(9,11),(9,12),(14,11),(14,12),(11,9),(12,9),(11,14),(12,14),(10,10),(10,13),(13,10),(13,13)]
    for z in ovl:
        for (x,y) in one: add(x,y,z,ovType)
    for z in ov2:
        for (x,y) in two: add(x,y,z,ovType)
    items=sorted(B.items(), key=lambda kv:(kv[0][2],))
    cost=sum({'wood':1,'stone':3,'iron':14}[t] for _,t in items)
    return [{"x":x,"y":y,"z":z,"type":t} for (x,y,z),t in items],cost
if __name__=='__main__':
    kw=eval(sys.argv[1]) if len(sys.argv)>1 else {}
    bl,c=gen(**kw)
    json.dump({"blocks":bl},open('fort.json','w'))
    print(len(bl),c)
