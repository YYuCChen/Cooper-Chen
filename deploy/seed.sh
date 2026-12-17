#!/bin/sh
# 仅用于单独授权后、应用停用时。目录由安装流程预备，参数为私有基准文件。
set -eu
dir=/var/local/data/CooperChen
test -d "$dir" && test ! -L "$dir" || exit 2
for f in service.v1 service.bak service.seed;do
 if test -e "$dir/$f" || test -L "$dir/$f";then echo 保留现有保养记录;exit 0;fi
done
test -f "$1" && test ! -L "$1" || exit 2
umask 022
tmp=$(mktemp "$dir/.seed.XXXXXX")
trap 'rm -f "$tmp"' EXIT
cat "$1" >"$tmp"
cmp "$1" "$tmp"
chmod 644 "$tmp"
ln "$tmp" "$dir/service.seed"
sync
