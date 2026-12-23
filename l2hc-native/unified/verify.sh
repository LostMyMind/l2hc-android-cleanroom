#!/usr/bin/env bash
# 统一单二进制的全码率 bit-exact 回归。
# 在分析机上运行（需要 golden PCM 与华为参考 md5）。
#   Usage: verify.sh <encoder_binary> <pcm_dir>
#     pcm_dir 需含: t1.pcm t3.pcm 48k_SIG1.pcm 48k_SIG2.pcm 48k_sil.pcm
set -uo pipefail
GF="${1:?usage: verify.sh <encoder> <pcm_dir>}"
PCMDIR="${2:-/tmp/realmus}"
TMP="${TMPDIR:-/tmp}/l2hc_unified_verify_$$"
mkdir -p "$TMP"
pass=0; fail=0
# 48k golden PCM 通常在 /tmp/ 而非 pcm_dir；自动回退查找。
resolve() {
  local f=$1
  if [ -f "$f" ]; then echo "$f"; return; fi
  local base; base=$(basename "$f")
  if [ -f "/tmp/$base" ]; then echo "/tmp/$base"; return; fi
  echo "$f"
}
check() {
  local name=$1 pcm=$2 rate=$3 N=$4 br=$5 frames=$6 exp=$7
  pcm=$(resolve "$pcm")
  [ -f "$pcm" ] || { echo "MISS $name ($pcm)"; fail=$((fail+1)); return; }
  "$GF" "$pcm" "$TMP/o.bin" "$frames" "$br" "$rate" "$N" >/dev/null 2>&1
  local got; got=$(md5sum "$TMP/o.bin" | cut -d' ' -f1)
  if [ "$got" = "$exp" ]; then
    echo "PASS $name rate=$rate br=$br"
    pass=$((pass+1))
  else
    echo "FAIL $name rate=$rate br=$br exp=$exp got=$got"
    fail=$((fail+1))
  fi
}

# 96 kHz / N=960 golden
check t1 "$PCMDIR/t1.pcm" 96000 960 320 32 e28c980e982dc6762574d09fb82c1a65
check t3 "$PCMDIR/t3.pcm" 96000 960 320 32 e313c9b5f94a64e25d68baa2e6bfcc7b
check t1 "$PCMDIR/t1.pcm" 96000 960 640 32 17b8405fa0b341198a05186e8ea392ec
check t3 "$PCMDIR/t3.pcm" 96000 960 640 32 38df9f6be21620f8e96f88b58d7ca6ea
check t1 "$PCMDIR/t1.pcm" 96000 960 960 32 f88e0971617124ac7442a354256d8f68
check t3 "$PCMDIR/t3.pcm" 96000 960 960 32 c474954529d78ba8d894700a3a53acee

# 48 kHz / N=480 华为 SO bit-exact（32 帧真值，96 帧全量亦逐字节一致）
check s1 "$PCMDIR/48k_SIG1.pcm" 48000 480 320 32 48de64d4374851ee1d42c020f934d061
check s2 "$PCMDIR/48k_SIG2.pcm" 48000 480 320 32 91d6185d10853905a3eeb448ab5bc0c5
check sil "$PCMDIR/48k_sil.pcm" 48000 480 320 32 019dce5a0178413b9988510430a947f6
check s1 "$PCMDIR/48k_SIG1.pcm" 48000 480 640 32 4013011f20ff9cd569a258a0ad9d6044
check s2 "$PCMDIR/48k_SIG2.pcm" 48000 480 640 32 59dbb74309a5a7843e61aa3dec7ac6b2
check sil "$PCMDIR/48k_sil.pcm" 48000 480 640 32 fc153856af0ad010d682d14ec361c979
# 48 kHz, N=480, br=960 华为 SO 32 帧真值
check s1 "$PCMDIR/48k_SIG1.pcm" 48000 480 960 32 8246b5e4f9408ec9e56c60c4361cd56a
check s2 "$PCMDIR/48k_SIG2.pcm" 48000 480 960 32 7afdf5005d0175f64dc116f0277062fa
check sil "$PCMDIR/48k_sil.pcm" 48000 480 960 32 b84bc29a3d92cdcece624a5fcd58da6f

# 96-127 kbps / N=960 tier0 原生 bit-exact（t1 2 帧，华为 SO 真值）
check t1_96 "$PCMDIR/t1.pcm" 96000 960 96 100 bf95c9d6f279e9a19dd8aa7d1db5a0e4
check t1_100 "$PCMDIR/t1.pcm" 96000 960 100 2 df520245a4c2506e5463a1403baa7ce5
check t1_127 "$PCMDIR/t1.pcm" 96000 960 127 2 2d45f4b1ed9a43b70d92022bf3e7c025

# 144 kbps / N=960 原生 bit-exact（t1 100 帧）
check t1_144 "$PCMDIR/t1.pcm" 96000 960 144 100 cfc979d5efb9648cb7716760e1f4bf15

# 44.1 kHz / N=480 原生 bit-exact（华为 SO 连续 16 帧真值）。
check t1_44100 "/tmp/real_44100_N480.pcm" 44100 480 320 16 500538c2c7a21ea8bc65eb630f9f190a
check t1_44100_640 "/tmp/real_44100_N480.pcm" 44100 480 640 16 d65f449f1617f2130e87e16cca49d62b
check t1_44100_960 "/tmp/real_44100_N480.pcm" 44100 480 960 16 a2986092db62397f091b0dabf4b9d9c4

# 88.2 kHz / N=960 原生 bit-exact（华为 SO 实测 16 帧，重采样 t1 PCM）。
# 注意: PCM 由分析机 /tmp/real_88200_N960.pcm 提供；md5 为华为 SO 输出。
check t1_88200 "/tmp/real_88200_N960.pcm" 88200 960 320 16 2e6dc32b38b5ede897c44adb74d432db

rm -rf "$TMP"
echo "=== $pass pass / $fail fail ==="
[ "$fail" -eq 0 ]
