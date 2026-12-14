import sys,re
def writes(fn):
    for ln in open(fn,errors='replace'):
        if ln.startswith('PACKBITS=') or ln.startswith('CTRACE:'):
            s=ln.strip().split('=',1)[-1] if '=' in ln else ln.strip()[7:]
            return [re.sub(r'@.*$','',w) for w in s.rstrip(',').split(',')]
    return []
c=writes(sys.argv[1]); h=writes(sys.argv[2])
a=int(sys.argv[3]); b=int(sys.argv[4])
print('idx | clean | hw')
for i in range(a-1, min(b,len(c),len(h))):
    mark='  <<<' if c[i]!=h[i] else ''
    print('%4d %6s %6s%s'%(i+1,c[i],h[i],mark))
