import sys,json
t=open(sys.argv[1]).read().split();nj,nb=int(t[0]),int(t[1]);v=t[2:]
nm=["T%d"%i for i in range(13)]+["L1","R1","L2","R2","LB","RB"]+["j%d"%i for i in range(nj)]
J={"j%d"%i:[float(v[2*i]),float(v[2*i+1])] for i in range(nj)}
b=list(map(int,v[2*nj:]));B=[]
for i in range(nb):
    a,c,m,n=b[4*i:4*i+4];B+=[[nm[a],nm[c],["wood","steel","cable"][m]]]*n
json.dump({"joints":J,"beams":B},open("bridge.json","w"))
