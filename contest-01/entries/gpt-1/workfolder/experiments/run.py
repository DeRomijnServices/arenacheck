import subprocess,json,sys
def encode(b):
 a=['0']*5760
 for k in b:a[k['z']*576+k['x']*24+k['y']]=str(['','wood','stone','iron'].index(k['type']))
 return ''.join(a)
if __name__=='__main__':
 n=sys.argv[1]
 subprocess.run(['./sim',n,'v'],input=n+' '+encode(json.load(open('fort.json'))['blocks'])+'\n',text=True)
