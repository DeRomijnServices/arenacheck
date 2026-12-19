from sim import *
T={'S':'stone','I':'iron','W':'wood','.':None}
def mk(layers):
    # layers[z] = string, char i = ring i type (ring0 = core column)
    bl=[]
    for z,row in enumerate(layers):
        R=len(row)-1
        for x in range(11-R,13+R):
            for y in range(11-R,13+R):
                if incore(x,y,z): continue
                d=int(max(abs(x-11.5),abs(y-11.5))-0.5)
                t=T[row[d]]
                if t: bl.append((x,y,z,t))
    bl.sort(key=lambda b:(b[2],max(abs(b[0]-11.5),abs(b[1]-11.5))))
    return bl
if __name__=='__main__':
    import sys
    cands=[
     ['.ISS','.SS','SSS','SSS'],
     ['.ISSW','.SS','SSS','SSS'],
     ['.ISSWW','.SS','SSS','SSS'],
     ['.IISW','.SS','SSS','SSS'],
     ['.IIS','.SS','SSS','SSS'],
     ['.IISS','.SS','SSS','SSS'],
     ['.ISSS','.SS','SSS','SSS'],
     ['.ISSSS','.SS','SSS','SSS'],
     ['.ISSS','.WS','WWS','SSS'],
     ['.ISSS','.SS','SSS','SS'],
     ['.ISSS','.SS','SS','SS'],
     ['.ISSS','.SS','SS','SS','S'],
     ['.ISSS','.SS','SSS','SSS','S'],
     ['.ISSS','.IS','ISS','SSS'],
     ['.ISSS','.SS','ISS','SSS'],
    ]
    for v in cands:
        b=mk(v)
        try: c=check(b)
        except AssertionError as e: print(v,'invalid',e); continue
        print(v,c,evalb(b,30),flush=True)
