import json
joints={f'b{i}':[4*i,-4] for i in range(1,12)}
beams=[]
for i in range(11):
    a=f'b{i}' if i else 'T0'; b=f'b{i+1}' if i<10 else 'T12'
    for k in range(4): beams.append([a,b,'wood'])
for i in range(12):
    a=f'T{i}'; b=f'b{i+1}' if i<11 else 'T12'
    c=f'b{i}' if i else 'T0'
    # T_i to lower right and lower left, avoiding duplicate at ends
    if i<11:
      for k in range(4): beams.append([a,f'b{i+1}','wood'])
    if i>0:
      for k in range(4): beams.append([a,f'b{i}','wood'])

for k in range(4): beams.append(['T12','b11','wood'])
json.dump({'joints':joints,'beams':beams},open('bridge.json','w'))
print(len(beams))
