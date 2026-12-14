import sys
def trace(fn):
    for ln in open(fn, errors='replace'):
        if ln.startswith('CTRACE:'):
            return [re.sub(r'@.*$','',x) for x in ln.strip()[7:].rstrip(',').split(',')]
    return []
import re
c=[re.sub(r'@.*$','',x) for x in trace(sys.argv[1])]
h=[re.sub(r'@.*$','',x) for x in trace(sys.argv[2])]  # hw (as CTRACE format) OR raw comma
if not h:
    for ln in open(sys.argv[2], errors='replace'):
        if ln.startswith('PACKBITS='):
            h=ln.strip()[9:].rstrip(',').split(','); break
print('clean writes', len(c), 'hw writes', len(h))
n=min(len(c),len(h))
for i in range(n):
    if c[i]!=h[i]:
        print('FIRST DIFF write#', i+1, 'clean=', c[i], 'hw=', h[i])
        print(' clean[%d:%d]'%(i-5,i+8), c[max(0,i-5):i+8])
        print(' hw   [%d:%d]'%(i-5,i+8), h[max(0,i-5):i+8])
        break
else:
    print('all', n, 'writes identical in prefix')
