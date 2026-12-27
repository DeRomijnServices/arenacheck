import subprocess,glob,sys,shutil
base=int(sys.argv[1]);src=eval(sys.argv[2]);T=eval(sys.argv[3]);S=eval(sys.argv[4]);secs=sys.argv[5]
def rank():
    P=[(f,subprocess.Popen(['./sa','x',f],stdout=subprocess.PIPE,text=True)) for f in glob.glob('[qrb]*.json.r')]
    L=[]
    for f,p in P:
        o=p.communicate()[0].split('\n')[-2].split()
        if o[1]=='1' and float(o[3])<=800: L.append((int(o[7]),-float(o[3]),float(o[5]),f))
    L.sort(reverse=True)
    U=[]
    for l in L:
        if not U or l[:3]!=U[-1][:3]: U.append(l)
    return U
L=rank();print(L[:7])
ps=[subprocess.Popen(['./sa',str(base+i),secs,str(T[i]),'.2','r%d.json'%(base+i),str(S[i]),L[src[i]][3]]) for i in range(len(src))]
[p.wait() for p in ps]
L=rank();print(L[:4]);shutil.copy(L[0][3][:-2],'bridge.json')
