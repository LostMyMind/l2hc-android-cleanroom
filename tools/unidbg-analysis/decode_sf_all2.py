import re
DEC={(3,2):0,(2,2):1,(1,2):2,(1,3):3,(0,4):4,(2,5):5,(3,5):6}
def parse_ch(seq,start):
    first=next((w for w in seq if w[0]==start and '20a20' in w[3]),None)
    if first is None: return None,None
    sf=[first[2]-8]; i=seq.index(first)+1
    while i<len(seq):
        w=seq[i]
        if '20a20' in w[3] and w[0]>start: break
        if '20a90' in w[3]:
            d=DEC.get((w[2],w[1]))
            if d is None: i+=1; continue
            i+=1; sg=0
            if d>0 and i<len(seq) and '20ab0' in seq[i][3]: sg=seq[i][2]; i+=1
            sf.append(sf[-1]+(d if sg else -d))
        else: i+=1
    return sf,i
hw_all={}
for l in open('/tmp/hdrbits1000.log'):
    m=re.match(r'HDR F(\d+) @(\d+) len=(\d+) v=(\d+) caller=0x([0-9a-f]+)',l)
    if m:
        f=int(m.group(1)); hw_all.setdefault(f,[]).append((int(m.group(2)),int(m.group(3)),int(m.group(4)),m.group(5)))
out=[]
for f in range(1,9):
    hw=hw_all.get(f,[])
    # find two 20a20 starts
    starts=[w[0] for w in hw if '20a20' in w[3]]
    if len(starts)<1: continue
    c0,_=parse_ch(hw,starts[0])
    c1,_=parse_ch(hw,starts[1]) if len(starts)>1 else ([],0)
    c0=(c0+[0]*32)[:32]; c1=(c1+[0]*32)[:32]
    out.append('{'+','.join(map(str,c0))+'},\t// F%d ch0'%(f-1))
    out.append('{'+','.join(map(str,c1))+'},\t// F%d ch1'%(f-1))
open('/tmp/hw_sf_all.txt','w').write('\n'.join(out))
print('\n'.join(out[:6]))
