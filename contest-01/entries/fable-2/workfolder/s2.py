from sim import *
def mk(ground, upper, top):
    bl=[]
    T=max(len(ground),len(upper)-1)
    for z in range(0,2+top):
        for x in range(11-T,13+T):
            for y in range(11-T,13+T):
                if incore(x,y,z): continue
                d=int(max(abs(x-11.5),abs(y-11.5))-0.5)
                if z==0:
                    if d-1<len(ground) and ground[d-1]: bl.append((x,y,z,ground[d-1]))
                else:
                    if d<len(upper) and upper[d]: bl.append((x,y,z,upper[d]))
    bl.sort(key=lambda b:(b[2],max(abs(b[0]-11.5),abs(b[1]-11.5))))
    return bl
S='stone';I='iron';W='wood'
if __name__=='__main__':
    cands={
     'IS/SSS/2':([I,S],[S,S,S],2),
     'ISS/SSS/2':([I,S,S],[S,S,S],2),
     'II/SSS/2':([I,I],[S,S,S],2),
     'IS/SS/2':([I,S],[S,S],2),
     'IS/SS/3':([I,S],[S,S],3),
     'ISS/SS/2':([I,S,S],[S,S],2),
     'IS/SSS/1':([I,S],[S,S,S],1),
     'IS/SSS/3':([I,S],[S,S,S],3),
     'IS/WWS/2':([I,S],[W,W,S],2),
     'SSS/SSS/2':([S,S,S],[S,S,S],2),
     'SSSS/SS/2':([S,S,S,S],[S,S],2),
    }
    for k,v in cands.items():
        b=mk(*v)
        try: c=check(b)
        except AssertionError as e: print(k,'invalid',e); continue
        print(k,c,evalb(b,20),flush=True)
