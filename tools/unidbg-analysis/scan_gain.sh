#!/bin/bash
cd /home/erhii/l2hc_re || exit 1
CP="/tmp/l2hc_classes:$(cat /tmp/l2hc_cp.txt):/home/erhii/l2hc_re/unidbg/unidbg-android/target/classes"
SO=/home/erhii/l2hc_re/libl2hcV2_huawei.so
SRC=.cache/cleanroom-playback/gen_frame_host.c
ORIG=third_party/l2hc-native/src/l2hc_native.c
cp "$ORIG" /tmp/l2hc_native.gorig.c

for GS in -8 -4 0 2 4 6 8 10 11 12; do
    sed -E "s/#define CLEANROOM_FIX_GAIN_START 0/#define CLEANROOM_FIX_GAIN_START $GS/" /tmp/l2hc_native.gorig.c > "$ORIG"
    gcc -O2 -DCLEANROOM_FIX_96K_ALIGN=600 -I third_party/l2hc-native "$SRC" -o /tmp/gen_gs -lm 2>/dev/null
    /tmp/gen_gs /tmp/gsf.bin > /tmp/gsfgen.log 2>&1
    GLOG=$(grep '^ENC' /tmp/gsfgen.log)
    java -Dout=/tmp/gsf.pcm -cp "$CP" com.github.unidbg.l2hc.L2hcDecode "$SO" /tmp/gsf.bin 96000 960 320 > /tmp/gsfdec.log 2>&1
    python3 - "$GS" "$GLOG" <<'PY'
import sys,math
gs=sys.argv[1]; glog=sys.argv[2]
try:
    d=open('/tmp/gsf.pcm','rb').read()
except:
    print('GAINSTART=%s DEC_FAIL %s'%(gs,glog)); sys.exit()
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
print('GAINSTART=%3s corr=%.4f lag=%d | %s'%(gs,best[0],best[1],glog))
PY
done
cp /tmp/l2hc_native.gorig.c "$ORIG"
echo "GAIN_SCAN_DONE"
