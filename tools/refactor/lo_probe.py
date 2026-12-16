#!/usr/bin/env python3
"""Low-bitrate bitstream structure probe.
Compare Huawei low-rate frames against 320k to identify whether low rate is
MDCT-with-coarser-quant or a distinct LPC/CELP parameter stream.
Usage: lo_probe.py <br96.bin> <br144.bin> ... <br320.bin> [frame_bytes...]
"""
import sys, math
from collections import Counter

files = sys.argv[1:]
for path in files:
    data = open(path, 'rb').read()
    # infer frame size from known rates or gcd of first diffs
    print(f"\n=== {path} ({len(data)} bytes) ===")
    # Try common frame sizes
    for fs in (120,180,240,320,360,400):
        if len(data) % fs == 0 and len(data)//fs >= 2:
            frames = [data[i:i+fs] for i in range(0,len(data),fs)]
            nf=len(frames)
            # byte 0 value across frames
            b0 = [f[0] for f in frames]
            # entropy of whole stream
            cnt=Counter(data); H=-sum((c/len(data))*math.log2(c/len(data)) for c in cnt.values())
            # per-frame first 8 bytes
            f0hex=' '.join(f'{x:02x}' for x in frames[0][:8])
            f1hex=' '.join(f'{x:02x}' for x in frames[1][:8]) if nf>1 else ''
            # bit 7 (msb) pattern in first byte
            print(f" fs={fs:4d} nf={nf:3d} b0={[hex(x) for x in b0[:8]]} entropy={H:.3f} distinct={len(cnt)}")
            print(f"        F0[0:8]={f0hex} | F1[0:8]={f1hex}")
            break
