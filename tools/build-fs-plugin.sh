#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TARGET="${1:-all}"

build_one() {
  local arch="$1" triple machine out target_dir
  case "$arch" in
    armv7)
      triple="arm-linux-gnueabihf.2.23"
      machine="ARM"
      out="$ROOT/native/dist"
      target_dir="$ROOT/libs"
      ;;
    arm64)
      triple="aarch64-linux-gnu.2.29"
      machine="AArch64"
      out="$ROOT/native/dist-arm64"
      target_dir="$ROOT/libs/arm64"
      ;;
    *)
      echo "Usage: $0 [armv7|arm64|all]" >&2
      return 2
      ;;
  esac

  local -a CC
  if command -v zig >/dev/null 2>&1; then
    CC=(zig cc -target "$triple")
  elif python3 -c "import ziglang" >/dev/null 2>&1; then
    CC=(python3 -m ziglang cc -target "$triple")
  else
    echo "zig is required" >&2
    return 1
  fi

  mkdir -p "$out" "$target_dir"
  local artifact="$out/libjsapi_fs.so"
  "${CC[@]}" -shared -fPIC -O2 -g0 -fvisibility=hidden \
    -I "$ROOT/native" "$ROOT/native/fs_plugin.c" \
    -Wl,-soname,libjsapi_fs.so -o "$artifact"

  [ "$(readelf -h "$artifact" | awk '/Machine:/ {print $NF}')" = "$machine" ]
  if [ "$arch" = armv7 ]; then
    readelf -A "$artifact" | grep -q 'Tag_ABI_VFP_args: VFP registers'
    local glibc="2.23"
  else
    local glibc="2.29"
  fi
  nm -D "$artifact" | grep -q ' T custom_init_jsapis'
  local max
  max="$(readelf -V "$artifact" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1 || true)"
  if [ -n "$max" ] && [ "$(printf '%s\n%s\n' "$glibc" "${max#GLIBC_}" | sort -V | tail -1)" != "$glibc" ]; then
    echo "GLIBC requirement exceeds $glibc: $max" >&2
    return 1
  fi

  cp "$artifact" "$target_dir/libjsapi_fs.so"
  if [ "$arch" = arm64 ]; then
    mkdir -p "$ROOT/libs/arm64-orange"
    cp "$artifact" "$ROOT/libs/arm64-orange/libjsapi_fs.so"
  fi
  echo "[fs] $arch ELF checks passed"
}

case "$TARGET" in
  all) build_one armv7; build_one arm64 ;;
  armv7|arm64) build_one "$TARGET" ;;
  *) echo "Usage: $0 [armv7|arm64|all]" >&2; exit 2 ;;
esac
