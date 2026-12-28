#!/usr/bin/env bash
# Differential host regression across the 28-combination real-music matrix.
# Usage: verify_host_matrix.sh <reference_encoder> <candidate_encoder> <pcm_dir>
# pcm_dir contains s1_<rate>.pcm ... s6_<rate>.pcm (24-bit stereo PCM).
# Optional: FRAMES=40 EXTRA_BRS="160 192 ..." bash verify_host_matrix.sh ...
set -uo pipefail
REF="${1:?usage: verify_host_matrix.sh <ref_encoder> <candidate_encoder> <pcm_dir>}"
NEW="${2:?usage: verify_host_matrix.sh <ref_encoder> <candidate_encoder> <pcm_dir>}"
PCMDIR="${3:?usage: verify_host_matrix.sh <ref_encoder> <candidate_encoder> <pcm_dir>}"
FRAMES="${FRAMES:-40}"
EXTRA_BRS="${EXTRA_BRS:-}"
RATES="44100 48000 88200 96000"
BRS="96 128 144 256 320 640 960"
TMP="${TMPDIR:-/tmp}/l2hc_matrix_$$"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT
pass=0; fail=0
for rate in $RATES; do
  for br in $BRS $EXTRA_BRS; do
    for s in s1 s2 s3 s4 s5 s6; do
      f="$PCMDIR/${s}_${rate}.pcm"
      [ -f "$f" ] || continue
      case "$rate" in 44100|48000) n=480 ;; *) n=960 ;; esac
      "$REF" "$f" "$TMP/ref.bin" "$FRAMES" "$br" "$rate" "$n" >/dev/null 2>&1 || { echo "FAIL ref $rate/$br/$s"; fail=$((fail+1)); continue; }
      "$NEW" "$f" "$TMP/new.bin" "$FRAMES" "$br" "$rate" "$n" >/dev/null 2>&1 || { echo "FAIL new $rate/$br/$s"; fail=$((fail+1)); continue; }
      if cmp -s "$TMP/ref.bin" "$TMP/new.bin"; then
        pass=$((pass+1))
      else
        echo "DIFF rate=$rate br=$br source=$s"
        fail=$((fail+1))
      fi
    done
  done
done
echo "=== $pass pass / $fail fail ==="
[ "$fail" -eq 0 ]
