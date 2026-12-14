import sys,re
lines=[l.strip() for l in open(sys.argv[1]) if l.startswith('PACKBITS=')]
s=lines[0][9:]
writes=s.rstrip(',').split(',')
rows=[]
for i,w in enumerate(writes):
    m=re.search(r'@([0-9a-f]+)$', w)
    if m: rows.append((i+1, m.group(1)))
prev=None; start=None
for n,pc in rows:
    if pc!=prev:
        if prev is not None:
            print('writes %d-%d PC=%s'%(start, last, prev))
        start=n; prev=pc
    last=n
if prev is not None:
    print('writes %d-%d PC=%s'%(start, last, prev))
