#!/usr/bin/env bash
# Build experiment APK: release APK with libl2hcV2.so replaced by bit-exact clean-room so.
# Single variable = so content only. Same keystore => install -r keeps LSPosed scope.
set -euo pipefail
ROOT="/g/CodecInjector"
CACHE="$ROOT/.cache/cleanroom-playback"
BT="G:/L2HC/work/tools/android-sdk/build-tools/36.0.0"
KS="$ROOT/keystore/lmmg.p12"
KPASS="87001080"
KALIAS="key0"
SRC_APK="$ROOT/app/build/outputs/apk/release/app-release.apk"
SO="$CACHE/libl2hc_bitexact.so"
WORK="$CACHE/bxapk"
OUT="$CACHE/bitexact-experiment.apk"

rm -rf "$WORK"; mkdir -p "$WORK/unz"
# Unpack original APK (release = Huawei so, md5 b064ffd0...)
unzip -q "$SRC_APK" -d "$WORK/unz"
# Replace ONLY the so
cp "$SO" "$WORK/unz/lib/arm64-v8a/libl2hcV2.so"
echo "=== so replaced, entry md5 ==="
md5sum "$WORK/unz/lib/arm64-v8a/libl2hcV2.so"
# Repack (store; zipalign will align)
( cd "$WORK/unz" && zip -q -r -0 "$WORK/unsigned.apk" . )
# Align + sign
"$BT/zipalign.exe" -p -f 4 "$WORK/unsigned.apk" "$WORK/aligned.apk"
"$BT/apksigner.bat" sign --ks "$KS" --ks-key-alias "$KALIAS" --ks-pass "pass:$KPASS" \
  --key-pass "pass:$KPASS" --v2-signing-enabled true --v3-signing-enabled true \
  --out "$OUT" "$WORK/aligned.apk"

echo "=== verify cert (should match release) ==="
"$BT/apksigner.bat" verify --print-certs "$OUT" 2>&1 | grep -iE "SHA-256|signer" | head -6
echo "=== final APK md5 ==="
md5sum "$OUT"
echo "=== so inside APK ==="
unzip -p "$OUT" lib/arm64-v8a/libl2hcV2.so | md5sum
echo "=== so expected ==="
md5sum "$SO"
