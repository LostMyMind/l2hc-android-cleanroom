#!/bin/bash
# 多信号低码率对拍：华为 oracle vs 自产工具（无 FULLINJ 注入）。
# 用法: reg_signal.sh <our_tool> <br> [frames] [sig1 sig2 ...]
# 信号从 /tmp/realmus/<sig>.pcm 读取；oracle 现场生成（同一 PCM，避免 PRNG 假象）。
cd /home/erhii/l2hc_re || exit 1
CP="/tmp/l2hc_classes2:/tmp/l2hc_classes:$(cat /tmp/l2hc_cp.txt):/home/erhii/l2hc_re/unidbg/unidbg-android/target/classes"
HW="$HOME/l2hc_re/libl2hcV2_huawei.so"
TOOL=${1:-/tmp/gf_util_base}
BR=${2:-96}
FR=${3:-8}
shift 3 2>/dev/null
SIGS="$@"
[ -z "$SIGS" ] && SIGS="t1 t3"
FS=$((BR*10/8))   # frame bytes at 960 samples / 96kHz: 96k->120, 144k->180
for name in $SIGS; do
  pcm="/tmp/realmus/${name}.pcm"
  [ -f "$pcm" ] || { echo "sig=$name MISSING pcm"; continue; }
  java -cp "$CP" com.github.unidbg.l2hc.OracleStream "$HW" "$pcm" "/tmp/rs_${name}_${BR}_hw.bin" 96000 960 $BR $FR >/dev/null 2>&1
  "$TOOL" "$pcm" "/tmp/rs_${name}_${BR}_our.bin" $FR $BR 96000 960 >/dev/null 2>&1
  python3 - "$name" "$BR" "$FS" "$FR" <<'PY'
import sys
name,br,fs,fr=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4])
a=open(f'/tmp/rs_{name}_{br}_hw.bin','rb').read()
b=open(f'/tmp/rs_{name}_{br}_our.bin','rb').read()
nf=min(len(a)//fs,len(b)//fs)
tot=0; bad=[]
for f in range(nf):
    x=a[f*fs:(f+1)*fs]; y=b[f*fs:(f+1)*fs]
    d=sum(1 for i in range(fs) if x[i]!=y[i]); tot+=d
    if d: bad.append(f"F{f}:{d}")
first=bad[0] if bad else "none"
print(f"sig={name:5s} br={br:3d} frames={nf} totaldiff={tot}/{nf*fs} badframes={len(bad)} first={first}")
PY
done
