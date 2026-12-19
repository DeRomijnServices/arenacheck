import json
def build(rows):
 b=[]
 for z,row in enumerate(rows):
  for x in range(24):
   for y in range(24):
    i,j=sorted([abs(x-11.5)-.5,abs(y-11.5)-.5],reverse=True)
    k=int(i*(i+1)/2+j)
    if k<len(row) and row[k] in 'wsi':
     b.append(dict(x=x,y=y,z=z,type=dict(w='wood',s='stone',i='iron')[row[k]]))
 def key(a):
  i,j=sorted([abs(a["x"]-11.5)-.5,abs(a["y"]-11.5)-.5],reverse=True)
  return i,j,a["z"]
 b.sort(key=key)
 print(len(b),sum(dict(wood=1,stone=3,iron=14)[a['type']] for a in b))
 json.dump(dict(blocks=b),open("fort.json","w"))
if __name__=='__main__':build(['.isssssssssss','.ss','sss','ss','s'])
