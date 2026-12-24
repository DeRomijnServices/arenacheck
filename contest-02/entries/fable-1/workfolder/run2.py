from sim import *
import sim
# diagnose: where do core hits come from? try many variants
def b2(R,parts):
    g=[]
    for i in range(R): g+=ring(8-i,0)
    d=[]
    for p in parts:
        k=p[0]
        if k=='ring': d+=ring(p[1],p[2])
        if k=='roof':
            for q in range(11,p[1]-1,-1): d+=ring(q,p[2])
    return g[:28]+d+g[28:]
V={
 'a':(3,[('ring',8,1),('ring',9,1),('roof',9,2),('roof',10,3)]),
 'b':(3,[('ring',8,1),('ring',9,1),('ring',10,1),('roof',9,2),('roof',10,3)]),
 'c':(3,[('ring',8,1),('ring',9,1),('ring',10,1),('roof',9,2),('roof',9,3)]),
 'd':(3,[('ring',8,1),('ring',9,1),('ring',10,1),('ring',8,2),('roof',9,2),('roof',10,3)]),
 'e':(4,[('ring',8,1),('ring',9,1),('ring',10,1),('roof',9,2),('roof',10,3)]),
 'f':(2,[('ring',8,1),('ring',9,1),('ring',10,1),('roof',9,2),('roof',9,3),('roof',10,4)]),
 'g':(3,[('ring',8,1),('ring',9,1),('ring',10,1),('roof',10,2),('roof',10,3)]),
}
if __name__=="__main__":
  for k,(R,p) in V.items():
      d=b2(R,p)
      try: c=valid(d)
      except AssertionError as e: print(k,'INVALID',e); continue
      print(k,c,score(d))
  