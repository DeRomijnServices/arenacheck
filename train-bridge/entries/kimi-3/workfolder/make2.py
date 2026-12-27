import json
j={f'a{i}':[4+8*i,-8] for i in range(6)}
b=[]
# lower nodes a0 x4 through a5 x44, triangular panels between even track joints
for i in range(6):
 a=f'a{i}'; l=f'T{2*i}'; m=f'T{2*i+1}'; r=f'T{2*i+2}'
 b += [[l,a,'steel'],[a,r,'steel'],[m,a,'wood']]
for i in range(5):b.append([f'a{i}',f'a{i+1}','cable'])
json.dump({'joints':j,'beams':b},open('bridge.json','w'))
