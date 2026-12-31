#!/usr/bin/env bash
# Build the unified clean-room L2HC encoder/decoder as an arm64 Android shared library.
# One source tree + one macro set from build.sh produces the host test binary
# and the production Android SO.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-$HERE/libl2hc_unified.so}"

find_clang() {
  if [ -n "${NDK_CLANG:-}" ]; then
    printf '%s\n' "$NDK_CLANG"
    return 0
  fi
  local ndk_root=""
  for r in "${ANDROID_NDK_HOME:-}" "${ANDROID_NDK_ROOT:-}" "${NDK_HOME:-}"; do
    if [ -n "$r" ] && [ -d "$r/toolchains/llvm/prebuilt" ]; then
      ndk_root="$r"; break
    fi
  done
  if [ -z "$ndk_root" ] && [ -n "${ANDROID_HOME:-}" ] && [ -d "$ANDROID_HOME/ndk" ]; then
    ndk_root="$(find "$ANDROID_HOME/ndk" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -n 1)"
  fi
  if [ -z "$ndk_root" ]; then
    echo "error: NDK not found. Set NDK_CLANG or ANDROID_NDK_HOME." >&2
    return 1
  fi
  local host=""
  case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) host="windows-x86_64" ;;
    Darwin) host="darwin-x86_64" ;;
    Linux) host="linux-x86_64" ;;
    *) echo "error: unsupported host: $(uname -s)" >&2; return 1 ;;
  esac
  local c="$ndk_root/toolchains/llvm/prebuilt/$host/bin/clang"
  [ -x "$c" ] || { echo "error: clang not found: $c" >&2; return 1; }
  printf '%s\n' "$c"
}

CLANG="$(find_clang)"
if command -v cygpath >/dev/null 2>&1; then
  OUT="$(cygpath -m "$OUT")"
  CLANG="$(cygpath -m "$CLANG")"
  HERE="$(cygpath -m "$HERE")"
fi
# Keep the same macro set as the host build, excluding obsolete/removed flags.
DEFS="$(grep -oE '\-D[A-Za-z0-9_]+(=[^ \\]+)?' "$HERE/build.sh" | sort -u | tr '\n' ' ')"

"$CLANG" --target=aarch64-linux-android24 -shared -O2 -ffp-contract=off -fno-strict-aliasing -fPIC \
  -fstack-protector-strong -D_FORTIFY_SOURCE=2 -fvisibility=default \
  -Wno-int-conversion -Wno-incompatible-pointer-types -Wno-implicit-function-declaration \
  -Wno-return-type -Wno-pointer-sign -Wno-void-ptr-dereference -Wno-dangling-else \
  -Wl,--pack-dyn-relocs=android -Wl,--no-undefined -Wl,-z,relro -Wl,-z,now \
  -Wl,-z,noexecstack -Wl,--version-script="$HERE/exports.map" -Wl,-s \
  $DEFS -I "$HERE/src" \
  "$HERE/src/l2hc_native.c" "$HERE/src/l2hc_decoder.c" \
  "$HERE/src/l2hc_decoder_bridge.c" "$HERE/src/l2hc_decoder_legacy.c" \
  "$HERE/src/l2hc_decoder_rodata.c" "$HERE/getparam_shim.c" -o "$OUT" -lm
echo "built $OUT"
