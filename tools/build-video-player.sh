#!/usr/bin/env bash
# Build the X5 native video player JSAPI (ARMv7 hard-float, glibc 2.23).
# Requires Zig or python ziglang; output is packaged from libs/ by aiot-cli.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="$ROOT/native/dist"
OUT="$OUT_DIR/libjsapi_player.so"
TARGET="$ROOT/libs/libjsapi_player.so"
TRIPLE="arm-linux-gnueabihf.2.23"

if command -v zig >/dev/null 2>&1; then
  CC=(zig cc -target "$TRIPLE")
elif python3 -c "import ziglang" >/dev/null 2>&1; then
  CC=(python3 -m ziglang cc -target "$TRIPLE")
else
  echo "zig is required (or install the ziglang Python package)" >&2
  exit 1
fi

mkdir -p "$OUT_DIR" "$ROOT/libs"
echo "[video-player] compiling native/player.c for $TRIPLE"
"${CC[@]}" -v -shared -fPIC -O2 -g0 -fvisibility=hidden \
  -I "$ROOT/native" "$ROOT/native/player.c" -lpthread \
  -Wl,-soname,libjsapi_player.so -o "$OUT"

machine="$(readelf -h "$OUT" | awk '/Machine:/ {print $NF}')"
[ "$machine" = "ARM" ] || { echo "Expected ARM ELF, got $machine" >&2; exit 1; }
readelf -A "$OUT" | grep -q 'Tag_ABI_VFP_args: VFP registers' || {
  echo "Expected ARM hard-float ABI" >&2; exit 1;
}
nm -D "$OUT" | grep -q ' T custom_init_jsapis' || {
  echo "custom_init_jsapis export missing" >&2; exit 1;
}
max="$(readelf -V "$OUT" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1 || true)"
if [ -n "$max" ] && [ "$(printf '%s\n%s\n' 2.23 "${max#GLIBC_}" | sort -V | tail -1)" != "2.23" ]; then
  echo "GLIBC requirement exceeds 2.23: $max" >&2
  exit 1
fi
cp "$OUT" "$TARGET"
echo "[video-player] ELF checks passed"
echo "[video-player] Built $TARGET"
