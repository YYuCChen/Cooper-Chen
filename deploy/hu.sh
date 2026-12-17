#!/bin/sh
# F56 only. No network, no HMI reload or automatic reboot. Run in a freshly verified staging directory.
set -eu
cd "$(dirname "$0")"
BASE=
df(){
 if [ "$1" != -Pi ]; then command df "$@"; return; fi
 shift
 for path do
   stat -f -c '%c %d' "$path" | awk -v path="$path" 'NF==2 && $1~/^[0-9]+$/ && $2~/^[0-9]+$/ && $1+0>=$2+0 && $1+0>0 {print path,$1,$1-$2,$2;ok=1} END{if(!ok)exit 1}' || return 1
 done
}
head(){
 if [ "$1" != -c ]; then command head "$@"; return; fi
 [ "$#" = 3 ] && dd if="$3" bs=1 count="$2"
}
grep(){
 case "$1" in
 -qx|-Fqx)
  [ "$#" = 3 ] || return 2
  awk -v wanted="$2" '$0==wanted{ok=1}END{if(!ok)exit 1}' "$3";;
 *) command grep "$@";;
 esac
}

op=$1
echo "stage=$op" >&2
die(){ echo "STOP $*" >&2; exit 1; }
[ "$(uname -s)" = Linux ] && [ "$(uname -m)" = armv7l ] && [ "$(id -u)" = 0 ] || die "not the designated head unit"
plugins="$BASE/opt/hmi/data/ro/Plugins"
services="$BASE/etc/systemd/system"
bin="$BASE/usr/local/bin"
data="$BASE/var/local/data/CooperChen"
app="$plugins/CooperChen"
unit="$services/cooper-chen.service"
link="$services/multi-user.target.wants/cooper-chen.service"
exe="$bin/cooper-worker"
rx="$bin/cc7-receiver"
old="$services/mini-stats-worker.service"
enabled="$services/multi-user.target.wants/mini-stats-worker.service"
spare="$BASE/var/local/mini-stats/mini_stats_worker"
hash(){ openssl dgst -sha256 "$1" | awk '{print $NF}'; }
verify(){
 while read -r digest file; do
    [ -n "$digest" ] && [ -f "$1$file" ] && [ "$(hash "$1$file")" = "$digest" ] || die "digest $file"
 done < "$2"
}
absent(){ for p do [ ! -e "$p" ] && [ ! -L "$p" ] || die "unexpected $p"; done; }
ro(){ awk '$2=="/" && $3=="ext4" {n++; if($4~/^ro(,|$)/) ok++} END{if(n!=1||ok!=1)exit 1}' "$BASE/proc/mounts" || die "root not ro"; }
seal(){ sync; mount -o remount,ro / || die "remount ro"; ro; }
writable(){ trap 'seal' EXIT; trap 'exit 2' HUP INT TERM; mount -o remount,rw /; }
closefs(){ seal; trap - EXIT HUP INT TERM; }
space(){
 free=$(df -Pk "$1" | awk 'END{print $4}')
 ino=$(df -Pi "$1" | awk 'END{print $4}')
 [ "$free" -gt "$2" ] && [ "$ino" -gt 32 ] || die "space or inodes $1"
}
# A single matching PID. Never kill an HMI or assume that stopping the service unloaded a plugin.
hmi(){
 count=0
 for p in "$BASE"/proc/[0-9]*; do
    [ -r "$p/comm" ] || continue
    read -r name < "$p/comm" || continue
    if [ "$name" = HmiMain3D ];then
      count=$((count+1)); hp=$p
      [ -r "$hp/maps" ] || die "no maps"
      if [ -n "$1" ];then
        awk -v pat="$1" '$0 ~ pat {bad=1} END {if(bad)exit 1}' "$hp/maps" || die "plugin mapping still resident or unreadable"
      fi
    fi
 done
 if [ "$count" = 0 ] && [ "${2:-}" = offline ];then return;fi
 [ "$count" = 1 ] || die "HmiMain3D count $count"
 owner=$(awk '/^Uid:/{u=$3}/^Gid:/{g=$3}END{print u ":" g}' "$hp/status")
 echo "$owner" | grep -Eq '^[0-9]+:[0-9]+$' || die "HMI identity"
}
notrunning(){
 for p in "$BASE"/proc/[0-9]*/exe; do
    target=$(readlink "$p" 2>/dev/null || :)
    case "$target" in */"$1"|*/"$1 (deleted)") die "process remains $1";; esac
 done
}
noStats(){
 absent "$old" "$enabled" "$plugins/MiniStatsApp" "$bin/mini_stats_worker" "$spare" "$BASE/tmp/mini_stats.sock" "$BASE/run/systemd/system/mini-stats-worker.service" "$BASE/tmp/mini_stats_worker"
 notrunning mini_stats_worker
}
noCooper(){
 absent "$rx" "$rx.new" "$app" "$link" "$unit" "$exe" "$app.new" "$exe.new" "$unit.new" "$BASE/run/cooper-chen.sock"
 notrunning cooper-worker
}
# Source and staging may contain partial installations. Check every entry before copying or deleting.
knownparts(){
 [ ! -L "$1" ] || die "symlink $1"
 if [ -e "$1" ];then
   [ -d "$1" ] || die "not a directory $1"
   for f in "$1"/* "$1"/.[!.]* "$1"/..?*;do
     [ ! -L "$f" ] || die "symlink $f"
     [ -e "$f" ] || continue
     name=${f##*/}
     [ -f "$f" ] && grep -Fqx "$(hash "$f")  CooperChen/$name" SHA256SUMS || die "unknown component $f"
   done
 fi
}
check(){
 ro;hmi "$1"
 verify "" SHA256SUMS;knownparts CooperChen;verify "$BASE/" runtime.sha
 for d in "$plugins" "$bin" "$services" "$services/multi-user.target.wants" "$BASE/var/local/data";do
   [ -d "$d" ] && [ ! -L "$d" ] || die "path $d"
 done
 # Account for simultaneous copies during recovery. These are working space checks, not RSS limits.
 space "$plugins" 2304;space "$bin" 2304;space "$BASE/var/local" 2048;space "$BASE/tmp" 4096
 awk '$2=="/"||$2=="/usr"||$2=="/usr/local"||$2=="/usr/local/bin" {if($4 ~ /(^|,)noexec(,|$)/) exit 1}' "$BASE/proc/mounts" || die "worker mount noexec"
}
allow(){
 [ "$BASE" != "" ] || [ "$PWD" != / ] || die "staging"
 [ "$1" = "$op" ] && [ "$2" = 'F56-PARKED' ] || die "operation not authorized"
}
# Mac pins the extracted version's manifest, including installed.sha.
receipt(){
 [ "$1" = "$(hash SHA256SUMS)" ] || die "stage receipt"
 verify "" SHA256SUMS
}
scan_all(){
 for m in "$BASE"/proc/[0-9]*/maps; do
   [ -r "$m" ] || { echo "unreadable $m" >&2; return 1; }
   flag=$(awk '/libCooperChen|libMiniStatsApp/{bad=1}END{print bad+0}' "$m") || return 1
   [ "$flag" = 0 ] || die "mapping busy $m"
 done
 return 0
}
unloaded(){
 for pass in 1 2 3;do
   hmi 'libMiniStatsApp|libCooperChen'
   if scan_all;then hmi 'libMiniStatsApp|libCooperChen';return 0;fi
   sleep 1
 done
 die "maps unavailable"
}
identity(){
 verify "$BASE/" installed.sha
 knownparts "$app"
 absent "$rx.new" "$app.new" "$exe.new" "$unit.new"
 [ "$(readlink "$link")" = /etc/systemd/system/cooper-chen.service ] || die "service link"
 for file in "$rx" "$app" "$app"/* "$exe" "$unit";do
   case "$file" in "$rx"|"$app"|"$exe"|*.so) mode=755;; *) mode=644;; esac
   [ ! -L "$file" ] && [ "$(stat -c '%u:%g:%a' "$file")" = "0:0:$mode" ] || die "permissions $file"
 done
}
receipt "$4"
ro;noStats
awk '$2=="/var/local" && $4 ~ /(^|,)noexec(,|$)/ {ok=1} END{if(!ok)exit 1}' "$BASE/proc/mounts" || die "noexec missing"
check ''
held="$BASE/opt/hmi/data/ro/.CooperChen.manifest.held"
entry="$app/CooperChen.manifest"
absent "$plugins/GaugeApp" "$plugins/MINIStats"
if [ "$op" != unpark ]; then absent "$held"; fi
case "$op" in
 preflight|prepare)
   unloaded;noCooper
   absent "$data"
   [ "$op" = prepare ] || exit 0
   allow "$2" "$3"
   mkdir -m 700 "$data"
   printf '0\n' > "$data/settings.txt"
   chmod 600 "$data/settings.txt"
   chown "$owner" "$data/settings.txt" "$data"
   exit 0;;
esac
[ -d "$data" ] && [ ! -L "$data" ] && [ "$(stat -c '%u:%g' "$data")" = "$owner" ] || die "data ownership"
absent "$data/app.disable" "$data/app-guard"
case "$op" in
 park|unpark)
   allow "$2" "$3"
   [ -d "$app" ] && [ ! -L "$app" ] || die "app path"
   if [ "$op" = park ]; then
     identity;from=$entry;to=$held
   else
     unloaded;from=$held;to=$entry
   fi
   absent "$to"
   [ -f "$from" ] && [ ! -L "$from" ] && cmp "$from" CooperChen/CooperChen.manifest || die "entry"
   [ "$(stat -c %d "$app")" = "$(stat -c %d "$BASE/opt/hmi/data/ro")" ] || die "different mounts"
   writable
   mv "$from" "$to"
   closefs
   cmp "$to" CooperChen/CooperChen.manifest;;
 empty) unloaded;noCooper;;
 ready) identity;unloaded;;
 inspect|verify)
   identity
   systemctl is-enabled cooper-chen.service
   if [ "$op" = verify ];then
      awk '/onInit: base onInit/{ok=0;init=1} /stable for 120 s: crash guard reset/{if(init)ok=1} END{if(!ok)exit 1}' "$data/gauge-app.log" || die "120s stability evidence missing"
      awk '$1>=120{ok=1} END{if(!ok)exit 1}' "$BASE/proc/uptime" || die "short uptime"
   fi
   [ "$(stat -c '%u:%g:%a' "$BASE/run/cooper-chen.sock")" = "$owner:600" ] || die "socket"
   for proc in HmiMain3D cooper-worker;do
     pid=$(pidof "$proc")
     case "$pid" in ''|*[!0-9]*) die "instance $proc";; esac
     service=HmiMain3D
     if [ "$proc" = cooper-worker ];then
       service=cooper-chen
       [ "$(readlink "$BASE/proc/$pid/exe")" = /usr/local/bin/cooper-worker ] || die "worker identity"
     fi
     [ "$(systemctl show "$service.service" -p MainPID)" = "MainPID=$pid" ] || die "pid"
     awk -v p="$pid" '{print p,$22}' "$BASE/proc/$pid/stat"
   done
   ro;noStats;verify "$BASE/" installed.sha
   [ "$(readlink "$link")" = /etc/systemd/system/cooper-chen.service ] && [ -S "$BASE/run/cooper-chen.sock" ] || die "activation"
   systemctl is-active cooper-chen.service
   hmi 'libMiniStatsApp'
   lib="$app/libCooperChen.so"
   [ ! -L "$app" ] && [ ! -L "$lib" ] || die "linked plugin"
   ino=$(stat -c %i "$lib")
   dev=$(stat -c %d "$lib")
   major=$(( (dev >> 8) & 4095 ))
   minor=$(( (dev & 255) | ((dev >> 12) & 1048320) ))
   device=$(printf '%02x:%02x' "$major" "$minor")
   awk -v lib="$lib" -v inode="$ino" -v dev="$device" '
     /libCooperChen[.]so/ {
       if($4!=dev || $5!=inode) bad=1
       path=$0
       path=substr(path,index(path,"/"))
       if(path!=lib)bad=1
       if($2 ~ /x/) active=1
     }
     END {if(!active || bad)exit 1}' "$hp/maps" || die "wrong plugin mapping";;
 install)
   allow "$2" "$3";receipt "$4";check 'libMiniStatsApp|libCooperChen';noStats;noCooper;unloaded
   [ ! -L "$data" ] || die "data path"
   absent "$data/app.disable" "$data/app-guard"
   unloaded
   writable
   mkdir "$app.new"
   for f in CooperChen/*;do cp "$f" "$app.new/";done
   chmod 755 "$app.new";chmod 644 "$app.new"/*;chmod 755 "$app.new/libCooperChen.so"
   cp cc7-receiver "$rx.new";chmod 755 "$rx.new"
   cp cooper-worker "$exe.new";chmod 755 "$exe.new"
   cp cooper-chen.service "$unit.new";chmod 644 "$unit.new"
   chown 0:0 "$rx.new" "$app.new" "$app.new"/* "$exe.new" "$unit.new"
   unloaded
   mv "$rx.new" "$rx";mv "$exe.new" "$exe";mv "$unit.new" "$unit"
   ln -s /etc/systemd/system/cooper-chen.service "$link"
   mv "$app.new" "$app"
   verify "$BASE/" installed.sha;closefs
   systemctl daemon-reload;systemctl start cooper-chen.service
   systemctl is-active cooper-chen.service
   i=0;while [ "$i" -lt 5 ] && [ ! -S "$BASE/run/cooper-chen.sock" ];do sleep 1;i=$((i+1));done
   [ -S "$BASE/run/cooper-chen.sock" ] || die "worker socket unavailable"
   ro;;
 remove|recover-parts)
   allow "$2" "$3";receipt "$4";ro;verify "" SHA256SUMS
   if [ "$op" = remove ];then identity;fi
   unloaded
   knownparts CooperChen;knownparts "$app";knownparts "$app.new"
   notrunning cc7-receiver
   for p in "$rx" "$rx.new" "$exe" "$exe.new" "$unit" "$unit.new";do
     [ ! -L "$p" ] || die "unexpected link"
     if [ -e "$p" ];then
        case "$p" in "$rx"|"$rx.new") src=cc7-receiver;; "$exe"|"$exe.new") src=cooper-worker;; *) src=cooper-chen.service;; esac
        [ -f "$p" ] && cmp "$p" "$src" || die "changed $p"
     fi
   done
   if [ -L "$link" ];then [ "$(readlink "$link")" = /etc/systemd/system/cooper-chen.service ] || die "link";else absent "$link";fi
   if [ -e "$unit" ];then
     systemctl daemon-reload
     systemctl stop cooper-chen.service
   fi
   notrunning cooper-worker;absent "$BASE/run/cooper-chen.sock";unloaded
   writable
   unloaded
   for dir in "$app" "$app.new";do
     if [ -d "$dir" ];then
       for f in CooperChen/*;do rm -f "$dir/$(basename "$f")";done
       rmdir "$dir"
     fi
   done
   rm -f "$rx" "$rx.new" "$link" "$unit" "$exe" "$unit.new" "$exe.new"
   closefs;systemctl daemon-reload;noCooper;;
 *) die "inspect ready empty remove install verify";;
esac
