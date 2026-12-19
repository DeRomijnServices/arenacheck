import json
def make(ground, layers):
 b=[]
 for z,l in enumerate([ground]+layers):
  for x in range(24):
   for y in range(24):
    i,j=sorted([abs(x-11.5)-.5,abs(y-11.5)-.5])
    t=l[int(j)] if j<len(l) else '-'
    if t!='-': b.append(dict(x=x,y=y,z=z,type=dict(s='stone',w='wood',i='iron')[t]))
 print(len(b),sum(dict(stone=3,iron=14,wood=1)[k['type']] for k in b))
 json.dump(dict(blocks=b),open('fort.json','w'))
if __name__=='__main__': make('-sssssww',['-ss','sss','ss','s'])
