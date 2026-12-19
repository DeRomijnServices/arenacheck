from search import *
def diamond(g,l):
 a=bytearray(encode(['']+l).encode())
 for k,(z,j,i) in enumerate(cells[:576]):
  if i+j and i+j<=len(g): a[k]=48+'-wsi'.index(g[i+j-1])
 return a.decode()
if __name__=='__main__':
 for g in ['iss','issw','isss','isssw','issss','isswww','iswsw','iiss','ii','iis','ssssss','sssssss','ssssssss','ssssssw','sssswww']:
  res=[]
  for wall in ['-s','-ss']:
   for roof in ['ss','sss','is']:
    for h in range(2,7):
     l=[wall,roof]+['ss']*(h-1)+['s']*2
     a=diamond(g,l)
     res.append((test(a),cost(a),l))
  print(g,max(res))
