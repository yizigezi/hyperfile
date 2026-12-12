#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="$ROOT/libs"
OUT="$OUT_DIR/libjsapi_reader.so"
TRIPLE="arm-linux-gnueabihf.2.23"
if command -v zig >/dev/null 2>&1; then CC=(zig cc -target "$TRIPLE")
elif python3 -c "import ziglang" >/dev/null 2>&1; then CC=(python3 -m ziglang cc -target "$TRIPLE")
else echo "zig is required" >&2; exit 1; fi
mkdir -p "$OUT_DIR"
"${CC[@]}" -shared -fPIC -O2 -g0 -fvisibility=hidden -I "$ROOT/native" "$ROOT/native/reader.c" -Wl,-soname,libjsapi_reader.so -o "$OUT"
[ "$(readelf -h "$OUT" | awk '/Machine:/ {print $NF}')" = ARM ]
readelf -A "$OUT" | grep -q 'Tag_ABI_VFP_args: VFP registers'
nm -D "$OUT" | grep -q ' T custom_init_jsapis'
max="$(readelf -V "$OUT" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1 || true)"
if [ -n "$max" ] && [ "$(printf '%s\n%s\n' 2.23 "${max#GLIBC_}" | sort -V | tail -1)" != 2.23 ]; then echo "GLIBC requirement exceeds 2.23: $max" >&2; exit 1; fi
echo "[reader] native JSAPI checks passed"
