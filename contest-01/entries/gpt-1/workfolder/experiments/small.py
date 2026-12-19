from diamond import *
def shape(g,l):
 a=bytearray(diamond(g,[]).encode())
 for k,(z,j,i) in enumerate(cells[576:576*(len(l)+1)],576):
  if i+j<l[z-1] and (z>=2 or j>0):a[k]=50
 return a.decode()
if __name__=='__main__':
 for g in ['isss','issss','isssw','ii','iis','ssssss']:
  res=[]
  for l in itertools.combinations_with_replacement(range(1,6),5):
   l=l[::-1]
   if l[0]<3:continue
   a=shape(g,l)
   res.append((test(a),cost(a),l))
  print(g,sorted(res)[-6:])
