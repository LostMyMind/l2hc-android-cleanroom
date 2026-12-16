#!/usr/bin/env bash
# Hard guard: the release SO (pure default macros) must stay byte-identical
# to the converged baseline md5 cfcaa2daf8c81b9d58ec04b3a96b97e2 through the
# whole architecture refactor. Any change means a numeric behavior changed.
set -euo pipefail
EXPECT=cfcaa2daf8c81b9d58ec04b3a96b97e2
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="${1:-/tmp/release_check.so}"
bash "$ROOT/tools/cleanroom-encoder/build.sh" "$OUT" >/dev/null
GOT="$(md5sum "$OUT" | cut -d' ' -f1)"
if [ "$GOT" = "$EXPECT" ]; then
  echo "PASS release SO md5=$GOT"
else
  echo "FAIL release SO md5=$GOT expected=$EXPECT"
  exit 1
fi
