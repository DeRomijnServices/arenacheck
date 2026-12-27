import math
def out(name,J,B):
    # symmetrise
    P={};js=[]
    for i in range(13):P[(4.*i,0.)]=i
    for i,p in enumerate([(0,-4),(48,-4),(0,-8),(48,-8),(-12,0),(60,0)]):P[(float(p[0]),float(p[1]))]=13+i
    def id(p):
        p=(round(p[0],1)+0.,round(p[1],1)+0.)
        if p not in P:P[p]=19+len(js);js.append(p)
        return P[p]
    S={}
    for a,b,m,n in B:
        for q in (0,1):
            f=(lambda p:(48-p[0],p[1])) if q else (lambda p:p)
            u,v=id(f(a)),id(f(b));S[(min(u,v),max(u,v),m)]=n
    with open('st'+name[1],'w') as f:
        f.write(f"{len(js)} {len(S)}\n")
        for p in js:f.write("%.1f %.1f\n"%p)
        for (a,b,m),n in S.items():f.write(f"{a} {b} {m} {n}\n")
def chain(start,ys,m,n,hm,hn,dm,dn,x0=1):
    B=[];pts=[start]+[(4.*(i+x0),float(y)) for i,y in enumerate(ys)]
    for a,b in zip(pts,pts[1:]):B.append((a,b,m,n))
    for i,p in enumerate(pts[1:]):
        k=i+x0
        if abs(p[1])>.6:B.append((p,(4.*k,0.),hm,hn))
        if k<6 and abs(p[1])>.6:
            B.append((p,(4.*(k+1),0.),dm,dn))
        if k>1 and abs(p[1])>.6: B.append((p,(4.*(k-1),0.),dm,dn))
    return B
para=lambda y0,ym:[y0+(ym-y0)*(1-((24-4*i)/24)**2) for i in range(1,7)]
out('sA',0,chain((0.,0.),[round(y,1) for y in para(0,-11)],2,2,1,1,0,1))
out('sB',0,chain((0.,-8.),[round(y,1)+.3 for y in para(-8,8)],0,4,2,1,2,1))
out('sC',0,chain((0.,-8.),[round(y,1)+.3 for y in para(-8,6)],0,2,2,1,0,1)+chain((0.,0.),[round(y,1) for y in para(0,-8)],2,1,0,1,0,1))
out('sD',0,chain((0.,-8.),[round(y,1)-1 for y in para(-8,0)],0,4,0,1,0,1))
# E: arch with cable x-bracing hangers and web between two chords
B=chain((0.,-8.),[round(y,1)+.3 for y in para(-8,10)],0,3,2,1,0,1)
out('sE',0,B)
B=chain((0.,0.),[round(y,1)+.2 for y in para(0,10)],0,3,2,1,0,1)
out('sF',0,B)
