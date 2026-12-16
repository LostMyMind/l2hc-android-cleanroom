#!/bin/bash
# Verify current refactor/src still produces the frozen golden bitstreams.
# Run on the analysis machine. Rebuilds with canonical macros, regenerates all
# golden cases into a temp dir, compares each .bin against the frozen manifest.
cd /home/erhii/l2hc_re/refactor || exit 1
G=./golden
TMP=./golden_check
rm -rf "$TMP"; mkdir -p "$TMP"

# rebuild from current source
./build_golden.sh /tmp/gf_check driver.c /home/erhii/l2hc_re/refactor/src >/dev/null 2>&1 || { echo "BUILD_FAIL"; exit 1; }
GF=/tmp/gf_check

# regenerate using the same case list as gen_golden.sh, into TMP
sed "s#G=./golden#G=$TMP#" gen_golden.sh > /tmp/gen_check.sh
bash /tmp/gen_check.sh >/dev/null 2>&1

# compare manifest md5s and actual bytes
fail=0
while IFS= read -r line; do
  name=$(echo "$line" | sed -E 's/^([^ ]+) .*/\1/')
  rate=$(echo "$line" | sed -E 's/.* rate=([0-9]+).*/\1/')
  br=$(echo "$line" | sed -E 's/.* br=([0-9]+).*/\1/')
  exp=$(echo "$line" | sed -E 's/.* md5=([0-9a-f]+).*/\1/')
  f="${name}_${rate}_${br}.bin"
  a="$G/$f"; b="$TMP/$f"
  if [ ! -f "$b" ]; then echo "FAIL $f missing"; fail=$((fail+1)); continue; fi
  got=$(md5sum "$b" | cut -d' ' -f1)
  if [ "$got" = "$exp" ] && cmp -s "$a" "$b"; then
    echo "PASS $f"
  else
    echo "FAIL $f exp=$exp got=$got"; fail=$((fail+1))
  fi
done < "$G/manifest.txt"
echo "=== $(( $(wc -l < "$G/manifest.txt") - fail ))/$(wc -l < "$G/manifest.txt") golden cases pass ==="
[ $fail -eq 0 ]
