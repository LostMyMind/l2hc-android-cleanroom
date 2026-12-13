#!/bin/bash
# Pure-software phase scan: gcc compile clean encoder with PHASE -> frame -> unidbg decode -> corr
cd ~/l2hc_re || exit 1
CP="/tmp/l2hc_classes:$(cat /tmp/l2hc_cp.txt):/home/erhii/l2hc_re/unidbg/unidbg-android/target/classes"
SO=/home/erhii/l2hc_re/libl2hcV2_huawei.so
SRC=.cache/cleanroom-playback/gen_frame_host.c
ORIG=third_party/l2hc-native/src/l2hc_native.c
cp "$ORIG" /tmp/l2hc_native.orig.c

for PH in 0 120 240 360 480 600 720 840 960 1080 1200; do
    # patch phase default
    sed -E "s/#define CLEANROOM_FIX_96K_PHASE 0/#define CLEANROOM_FIX_96K_PHASE $PH/" /tmp/l2hc_native.orig.c > "$ORIG"
    gcc -O2 -I third_party/l2hc-native "$SRC" -o /tmp/gen_frame -lm 2>/dev/null
    /tmp/gen_frame /tmp/cf.bin > /tmp/gen.log 2>&1
    GAIN=$(grep -o 'gain=[-0-9]*' /tmp/gen.log | head -1)
    java -Dout=/tmp/cf.pcm -cp "$CP" \
        com.github.unidbg.l2hc.L2hcDecode "$SO" /tmp/cf.bin 96000 960 320 > /tmp/dec.log 2>&1
    python3 - "$PH" "$GAIN" <<'PY'
import sys,math
ph,gain=sys.argv[1],sys.argv[2]
try:
    d=open('/tmp/cf.pcm','rb').read()
except:
    print('PHASE=%s %s DEC_FAIL'%(ph,gain)); sys.exit()
dec=[]
for i in range(len(d)//6):
    v=d[i*6]|(d[i*6+1]<<8)|(d[i*6+2]<<16)
    if v&0x800000:v-=0x1000000
    dec.append(float(v))
ref=[(math.sin(2*math.pi*440*(i/96000))*0.5+math.sin(2*math.pi*1200*(i/96000))*0.3)*8388600 for i in range(960)]
def corr(a,b):
    ma=sum(a)/len(a);mb=sum(b)/len(b)
    va=sum((x-ma)**2 for x in a);vb=sum((y-mb)**2 for y in b)
    if va<1e-20 or vb<1e-20:return 0
    return sum((x-ma)*(y-mb) for x,y in zip(a,b))/math.sqrt(va*vb)
best=(-2,0)
for lag in range(-480,481):
    a=dec[lag:lag+960] if lag>=0 else dec[:960+lag]
    b=ref if lag>=0 else ref[-lag:]
    if len(a)<100:continue
    c=corr(a,b)
    if c>best[0]:best=(c,lag)
print('PHASE=%4s %s corr=%.4f lag=%d'%(ph,gain,best[0],best[1]))
PY
done
cp /tmp/l2hc_native.orig.c "$ORIG"
echo "SCAN_DONE"
