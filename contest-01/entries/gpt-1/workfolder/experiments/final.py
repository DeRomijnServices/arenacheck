from small import *
d=unpack(open('local0').read())
d[0,5,0]=int(sys.argv[2])
a=pack(d)
save(a)
b=json.load(open('fort.json'))['blocks']
def order(k):
 z=k['z']
 return abs(k['x']-11.5)+abs(k['y']-11.5)+max(z-1,0),z
b.sort(key=order)
json.dump({'blocks':b},open('fort.json','w'))
