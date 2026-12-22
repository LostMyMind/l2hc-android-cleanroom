#!/usr/bin/env bash
# 用 NDK clang 把统一源码编成 arm64 Android SO（真正可交付产物）。
# 宏集与 build.sh（host 单二进制）完全一致：一份源码、一组配置、一个二进制。
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-$HERE/libl2hc_unified.so}"
CLANG="${NDK_CLANG:-G:/L2HC/work/tools/android-sdk/ndk/30.0.16138531/toolchains/llvm/prebuilt/windows-x86_64/bin/clang.exe}"

# 提取 build.sh 里的全部 -D 宏（不含 include/output/源文件部分）
DEFS="$(grep -oE '\-D[A-Za-z0-9_]+(=[^ \\]+)?' "$HERE/build.sh" | sort -u | tr '\n' ' ')"

if command -v cygpath >/dev/null 2>&1; then
  OUT="$(cygpath -m "$OUT")"; CLANG="$(cygpath -m "$CLANG")"; HERE="$(cygpath -m "$HERE")"
fi

"$CLANG" --target=aarch64-linux-android24 -shared -O2 -ffp-contract=off -lm -fPIC \
  -fvisibility=default $DEFS -I "$HERE/src" \
  "$HERE/src/l2hc_native.c" "$HERE/getparam_shim.c" -o "$OUT"
echo "built $OUT"
