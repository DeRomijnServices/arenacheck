import json, sys

def block(x,y,z,t='stone'):
    return {'x':x,'y':y,'z':z,'type':t}

def design(mode=0):
    b=[]
    # Solid four-cell-thick ground rampart around the mandatory clear square.
    thick = 5 if mode==1 else 4
    lo=9-thick; hi=14+thick
    for x in range(lo,hi+1):
      for y in range(lo,hi+1):
        if not (9<=x<=14 and 9<=y<=14):
          b.append(block(x,y,0))
    # Repairable second-storey curtain wall.
    for x in range(8,16):
      for y in range(8,16):
        if x in (8,15) or y in (8,15):
          b.append(block(x,y,1))
    # Full stone roof, supported by the curtain and the core.
    for x in range(8,16):
      for y in range(8,16):
        b.append(block(x,y,2))
    return b

if __name__=='__main__':
    mode=int(sys.argv[1]) if len(sys.argv)>1 else 0
    b=design(mode)
    json.dump({'blocks':b},open('fort.json','w'),separators=(',',':'))
    print(len(b),sum({'wood':1,'stone':3,'iron':14}[q['type']] for q in b))
