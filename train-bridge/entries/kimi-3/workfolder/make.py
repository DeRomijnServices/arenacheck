import json
# parabolic tied arch below the track
ys=[0,-4,-7,-9,-10.7,-11.7,-12,-11.7,-10.7,-9,-7,-4,0]
j={f'a{i}':[4*i,ys[i]] for i in range(1,12)}
b=[]
# steel tension tie beside the free track
for i in range(12): b.append([f'T{i}',f'T{i+1}','steel'])
# arch ribs
names=['T0']+[f'a{i}' for i in range(1,12)]+['T12']
for i in range(12): b.append([names[i],names[i+1],'steel'])
# hangers
for i in range(1,12): b.append([f'T{i}',f'a{i}','cable'])
json.dump({'joints':j,'beams':b},open('bridge.json','w'))
print(sum((5 if m=='steel' else 1.5 if m=='cable' else 1)*(((j.get(a,{'T0':[0,0]}).get(a,[0,0]))[0]-(j.get(c,{'T0':[0,0]}).get(c,[0,0]))[0])**2+((j.get(a,{'T0':[0,0]}).get(a,[0,0]))[1]-(j.get(c,{'T0':[0,0]}).get(c,[0,0]))[1])**2)**.5 for a,c,m in b))
