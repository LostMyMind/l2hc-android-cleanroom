#!/usr/bin/env bash
# 同实例码率切换回归：验证切换段 == 独立编码段（与华为行为一致）。
# 华为 SO 实测（HwRateSwitch）：切换段与独立段逐字节一致（帧相位连续）。
# 基准用独立进程编码（干净相位），避免同进程多实例共享全局相位计数器。
#   Usage: verify_switch.sh <build.sh> <pcm>   (在分析机运行)
set -uo pipefail
BUILD="${1:?usage: verify_switch.sh <build.sh> <pcm>}"
PCM="${2:-/tmp/realmus/t1.pcm}"
HERE="$(cd "$(dirname "$BUILD")" && pwd)"
GF="${HERE}/gen_frame_unified"
SW="${HERE}/sw_verify"
TMP="${TMPDIR:-/tmp}/l2hc_sw_verify_$$"

[ -x "$GF" ] || { echo "BUILD gen_frame_unified first (bash build.sh)"; exit 1; }
DEFS="$(grep -oE '\-D[A-Za-z0-9_]+(=[^ \\]+)?' "$BUILD" | sort -u | tr '\n' ' ')"
if ! gcc -O2 -ffp-contract=off $DEFS -I "$HERE" -I "$HERE/src" "$HERE/sw_clean.c" -o "$SW" -lm 2>/dev/null; then
  echo "BUILD_FAIL"; exit 1;
fi
mkdir -p "$TMP"

pass=0; fail=0
for pair in "144 320" "320 144"; do
  set -- $pair
  ra=$1 rb=$2
  d="$TMP/$ra-$rb"; mkdir -p "$d"
  # 干净基准：独立进程各自编码 3n 帧
  "$GF" "$PCM" "$d/base_A.bin" 60 "$ra" 96000 960 >/dev/null 2>&1
  "$GF" "$PCM" "$d/base_B.bin" 60 "$rb" 96000 960 >/dev/null 2>&1
  # 同实例切换 A->B->A
  "$SW" "$PCM" "$d" 20 "$ra" "$rb" >/dev/null 2>&1
  res=$(SWDIR="$d" python3 - <<'PY'
import os
d=os.environ['SWDIR']
def rd(p): return open(p,'rb').read()
def df(a,b): return sum(x!=y for x,y in zip(a,b))
s1=rd(d+'/sw_p1.bin'); s2=rd(d+'/sw_p2.bin'); s3=rd(d+'/sw_p3.bin')
bA=rd(d+'/base_A.bin'); bB=rd(d+'/base_B.bin')
n,m=len(s1),len(s2)
# p1/p3 = rate A (n bytes/frame block); p2 = rate B (m bytes).
print(df(s1,bA[:n]), df(s2,bB[m:2*m]), df(s3,bA[2*n:3*n]))
PY
)
  if [ "$res" = "0 0 0" ]; then
    echo "PASS switch ${ra}->${rb}->${ra} ($res)"
    pass=$((pass+1))
  else
    echo "FAIL switch ${ra}->${rb}->${ra} ($res)"
    fail=$((fail+1))
  fi
done

rm -rf "$TMP" "$SW"
echo "=== $pass pass / $fail fail ==="
[ "$fail" -eq 0 ]
