#!/bin/bash
# Generate frozen golden bitstreams on the analysis machine using the converged
# attack-build macros. Run AFTER uploading refactor/src and building /tmp/gf_golden.
# Produces /home/erhii/l2hc_re/refactor/golden/manifest.txt with per-frame md5.
cd /home/erhii/l2hc_re/refactor || exit 1
G=./golden
mkdir -p "$G"
GF=/tmp/gf_golden
: > "$G/manifest.txt"

# name:pcm:rate:N:bitrate_list
run() {
  local name=$1 pcm=$2 rate=$3 N=$4 br=$5 frames=$6
  [ -f "$pcm" ] || { echo "MISS $name $pcm" >> "$G/manifest.txt"; return; }
  local out="$G/${name}_${rate}_${br}.bin"
  "$GF" "$pcm" "$out" "$frames" "$br" "$rate" "$N" >/dev/null 2>&1
  local md5; md5=$(md5sum "$out" | cut -d' ' -f1)
  local sz; sz=$(stat -c%s "$out")
  echo "$name rate=$rate N=$N br=$br frames=$frames bytes=$sz md5=$md5" >> "$G/manifest.txt"
}

# 96k / N=960, all 3 bitrates, deterministic + real music + edge signals
for br in 320 640 960; do
  run t1     /tmp/realmus/t1.pcm  96000 960 $br 32
  run t3     /tmp/realmus/t3.pcm  96000 960 $br 32
  run real   /tmp/real.pcm        96000 960 $br 32
  run music32 /tmp/music32.pcm    96000 960 $br 32
  run noise  /tmp/u_noise.pcm     96000 960 $br 1
  run drum   /tmp/u_drum.pcm      96000 960 $br 1
done

# 48k / N=480, converged rates
for br in 320 640; do
  run s1     /tmp/48k_SIG1.pcm    48000 480 $br 32
  run s2     /tmp/48k_SIG2.pcm    48000 480 $br 32
  run sil    /tmp/48k_sil.pcm     48000 480 $br 32
done

echo "=== golden manifest ==="
cat "$G/manifest.txt"
