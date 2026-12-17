#!/bin/bash
# 本机离线构建。绝不调用车机部署脚本。
set -eu
cd "$(dirname "$0")"
mkdir -p work out
umask 077
stage=${1:-private}
test -s "$stage/runtime.tar" || { echo 'Missing runtime.tar. See docs/INSTALL.md'; exit 1; }
export ZIG="${ZIG:-zig}" READELF="${READELF:-llvm-readelf}" LLVM_IFS="${LLVM_IFS:-llvm-ifs}"
export ZIG_GLOBAL_CACHE_DIR="$PWD/work/zig" PYTHONNOUSERSITE=1
unset PYTHONOPTIMIZE
python3 -B toolchain/atlas.py
test "$("$ZIG" version)" = 0.15.2
export TMPDIR="$PWD/work"
b=$(mktemp -d "$PWD/work/arm.XXXXXX")
trap 'rm -rf "$b"' EXIT
export ZIG_LOCAL_CACHE_DIR="$b/cache"
for n in vmostclient vmost; do tar -xOf "$stage/runtime.tar" "usr/local/lib/lib$n.so.1.6.0" > "$b/lib$n.so";done
"$ZIG" cc -target arm-linux-gnueabihf.2.15 -mcpu=cortex_a15+neon -Os -fstack-usage -s worker/*.c -L"$b" -lvmostclient -lvmost -lm -Wl,-rpath,/usr/local/lib -Wl,--allow-shlib-undefined -o out/cooper-worker
python3 -B toolchain/jcw_arm.py build --runtime "$stage/runtime.tar" --package out/frontend.tar
find "$b" -name '*.su' -exec cat {} + | LC_ALL=C sort -u > out/arm-stack.txt
"$ZIG" cc -target arm-linux-gnueabihf.2.15 -mcpu=cortex_a15+neon -Os -s tools/receiver.c -o out/cc7-receiver
python3 -B toolchain/release.py "$stage"
