import json
costs={'wood':1,'stone':3,'iron':14}
def add(b,x,y,z,t='stone'): b.append(dict(x=x,y=y,z=z,type=t))
def ring(b,lo,hi,z=0,t='stone',checker=False):
 for x in range(lo,hi+1):
  for y in range(lo,hi+1):
   if x in (lo,hi) or y in (lo,hi):
    tt=('wood' if (x+y+z)%2==0 else 'stone') if checker else t
    add(b,x,y,z,tt)
def make():
 b=[]
 for lo in range(5,9): ring(b,lo,23-lo)
 posts=[(8,10),(8,13),(15,10),(15,13),(10,8),(13,8),(10,15),(13,15)]
 for x,y in posts: add(b,x,y,1);add(b,x,y,2)
 for x in range(9,15):
  for y in range(9,15): add(b,x,y,2)
 for x in range(8,16):
  for y in range(8,16): add(b,x,y,3,'wood' if (x+y+3)%2==0 else 'stone')
 # Repair the isolated outer ring last.
 ring(b,4,19,0,checker=True)
 return {'blocks':b}
if __name__=='__main__':
 d=make();json.dump(d,open('fort.json','w'),indent=2)
 print(len(d['blocks']),sum(costs[x['type']] for x in d['blocks']))
