#!/usr/bin/env python3
"""Measure per-sample SNR between decoded PCM and original PCM.
Both are 24-bit LE packed stereo (6 bytes/frame-sample): [L0 R0 L1 R1 ...].
Usage: dec_snr.py <orig.pcm> <dec.pcm> [max_samples]
"""
import sys, struct, math

def read24(buf, off):
    v = buf[off] | (buf[off+1]<<8) | (buf[off+2]<<16)
    if v & 0x800000: v -= 0x1000000
    return v

orig = open(sys.argv[1], 'rb').read()
dec  = open(sys.argv[2], 'rb').read()
mx = int(sys.argv[3]) if len(sys.argv)>3 else len(orig)//6
n = min(len(orig)//6, len(dec)//6, mx)

# global (no lag) and lag search per channel
def stats(lag, ch):
    se=0.0; se0=0.0; n2=0; maxe=0.0
    for i in range(n):
        j=i+lag
        if j<0 or j>=n: continue
        a=read24(orig, i*6+ch*3)/8388608.0
        b=read24(dec,  j*6+ch*3)/8388608.0
        e=b-a
        se+=e*e; se0+=a*a; n2+=1
        if abs(e)>maxe: maxe=abs(e)
    snr=10*math.log10(se0/se) if se>0 else float('inf')
    return snr, maxe

print(f"samples={n} (orig={len(orig)//6} dec={len(dec)//6})")
for ch,name in ((0,'L'),(1,'R')):
    s0,e0=stats(0,ch)
    best=(-1e9,0,0)
    for lag in range(-20,21):
        s,e=stats(lag,ch)
        if s>best[0]: best=(s,lag,e)
    print(f"{name}: SNR@0={s0:.2f}dB maxerr@0={e0:.4f} | best lag={best[1]} SNR={best[0]:.2f}dB")

# bit-exact sample fraction at lag 0
exact=0; total=0
for i in range(n):
    for ch in (0,1):
        a=read24(orig,i*6+ch*3); b=read24(dec,i*6+ch*3)
        if a==b: exact+=1
        total+=1
print(f"exact 24-bit samples (lag0): {exact}/{total} = {100.0*exact/total:.3f}%")
