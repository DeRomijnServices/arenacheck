import json,math,os
J={f'b{i}':[4*i,-int(os.getenv('H','8'))] for i in range(1,12)}
B=[]
nb=int(os.getenv('NB','2')); nblist=list(map(int,os.getenv('NBL','').split(','))) if os.getenv('NBL') else [nb]*10
for i in range(1,11):
 for k in range(nblist[i-1]):B.append([f'b{i}',f'b{i+1}','cable'])
for i in range(1,12):
 if i in (1,2,10,11):B.append([f'T{i}',f'b{i}','steel'])
 else:
  for k in range(int(os.getenv('NV','4'))):B.append([f'T{i}',f'b{i}','wood'])
ndlist=list(map(int,os.getenv('NDL','').split(','))) if os.getenv('NDL') else [int(os.getenv('ND','1'))]*11
for i in range(11):
 for k in range(ndlist[i]):B.append([f'T{i}',f'b{i+1}','cable'])
odlist=list(map(int,os.getenv('ODL','').split(','))) if os.getenv('ODL') else [int(os.getenv('NDO','1'))]*11
for i in range(1,12):
 for k in range(odlist[i-1]):B.append([f'b{i}',f'T{i+1}','cable'])
for i in map(int,os.getenv('TE','').split(',')) if os.getenv('TE') else []:B.append([f'T{i}',f'T{i+1}','steel'])
for i in map(int,os.getenv('VPLUS','').split(',')) if os.getenv('VPLUS') else []:B.append([f'T{i}',f'b{i}','wood'])
# optional top steels
for i in range(int(os.getenv('NT','0'))):B.append([f'T{i}',f'T{i+1}','steel'])
json.dump({'joints':J,'beams':B},open('bridge.json','w'))
P={**J,**{f'T{i}':[4*i,0] for i in range(13)}}
c=sum({'wood':1,'steel':5,'cable':1.5}[m]*math.dist(P[a],P[b]) for a,b,m in B)
print(len(J),len(B),c)
