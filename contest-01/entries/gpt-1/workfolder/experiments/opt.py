import subprocess,sys,itertools,json,random
N=int(sys.argv[1])
p=subprocess.Popen(['./sim',str(N)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
cells=[]
for z in range(10):
 for x in range(24):
  for y in range(24):
   i,j=sorted([int(abs(x-11.5)),int(abs(y-11.5))])
   cells.append((z,j,i))
def encode(l):
 a=bytearray(b'0'*5760)
 for k,(z,j,i) in enumerate(cells[:len(l)*576]):
  if j<len(l[z]):
   t=l[z][j]
   a[k]=48+('-wsi'.index(t if type(t)==str else t[i]))
 return a.decode()
def cost(a):return a.count('1')+3*a.count('2')+14*a.count('3')
def test(a,m=N):
 if cost(a)>1000:return -1
 print(m,a,file=p.stdin,flush=True)
 return float(p.stdout.readline().split()[0])
def save(a):
 b=[dict(x=k//24%24,y=k%24,z=k//576,type=['','wood','stone','iron'][int(t)]) for k,t in enumerate(a) if t!='0']
 json.dump(dict(blocks=b),open('fort.json','w'))
if __name__=='__main__':
 results=[]
 for ground in ['-ii','-iss','-is','-isss','-issw','-issww','-ssss','-sssss','-ssssss','-sssww','-sswwww','-sssw','-sis','-si','-iwwww','-iwss']:
  best=[]
  for wall,roof,h in itertools.product(['-s','-ss','-i'],['ss','sss','s','is'],range(2,7)):
   l=[ground,wall,roof]+['ss']*(h//2-1)+['s']*(h-h//2)
   a=encode(l)
   best.append((test(a),cost(a),l))
  print(max(best),flush=True)
