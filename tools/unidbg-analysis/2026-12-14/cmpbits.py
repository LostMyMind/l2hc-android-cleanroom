import sys
c=open(sys.argv[1],'rb').read()
h=open(sys.argv[2],'rb').read()
def bits(d):
    return ''.join(format(x,'08b') for x in d)
bc,bh=bits(c),bits(h)
nb=min(len(bc),len(bh))
diff=[i for i in range(nb) if bc[i]!=bh[i]]
bdiff=[i for i in range(min(len(c),len(h))) if c[i]!=h[i]]
print('byte DIFF', len(bdiff), '/', len(c), 'first_byte', bdiff[0] if bdiff else -1)
print('first_bit_diff', diff[0] if diff else -1, 'common_prefix_bits', diff[0] if diff else nb)
fb=(diff[0]//8) if diff else 0
print('around first diff byte', fb)
print('clean bytes:', ' '.join('%02x'%x for x in c[max(0,fb-2):fb+10]))
print('hw    bytes:', ' '.join('%02x'%x for x in h[max(0,fb-2):fb+10]))
print('clean bits[%d:%d]:'%(fb*8,fb*8+80), bc[fb*8:fb*8+80])
print('hw    bits[%d:%d]:'%(fb*8,fb*8+80), bh[fb*8:fb*8+80])
