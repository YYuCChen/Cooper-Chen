#!/bin/sh
# Optional, authorized stationary Linux HU only. No file writes, no process changes.
# Collect stdout externally. No VIN, network addresses, command lines, maps or raw logs.

p=${1:-/proc}
[ "$p" != /proc ] || [ "$(uname -s)" = Linux ] || exit 2
[ -r "$p/meminfo" ] || exit 2
if [ "$p" = /proc ]; then
 uname -rm
 if [ -r /etc/version ]; then head -n 1 /etc/version | grep -E '^[0-9]{12}$' || :; fi
 df -k / /var/local /tmp /opt/hmi/data/ro/Plugins
 grep ' / ' "$p/mounts" | awk '{print "root_mount", $3, $4}' | cut -d, -f1
fi
head -n 1 "$p/uptime"
grep -E '^(MemTotal|MemFree|MemAvailable|Buffers|Cached|Shmem|SReclaimable|SwapTotal|SwapFree|Dirty|Writeback|Slab|CmaTotal|CmaFree):' "$p/meminfo"
grep -E '^cpu ' "$p/stat"
grep -E '^(pgmajfault|pswpin|pswpout|allocstall|oom_kill) ' "$p/vmstat"
found=0
for d in "$p"/[0-9]*; do
 [ -r "$d/comm" ] || continue
 read -r procname < "$d/comm" || continue
 case "$procname" in
 HmiMain3D|cooper-worker|mini_stats_work*) ;;
 *) continue;;
 esac
 [ "$procname" != HmiMain3D ] || found=1
 grep -E '^(Name|Pid|VmPeak|VmSize|VmHWM|VmRSS|VmData|VmStk|VmSwap|Threads):' "$d/status"
 awk '{print "cpu_ticks", $14+$15, "start_ticks", $22}' "$d/stat"
 if [ -r "$d/smaps" ]; then
 awk '/^Pss:/{s+=$2;n++} /^Private_(Clean|Dirty):/{v+=$2} END{if(n)print "PSS_kB",s,"Private_kB",v}' "$d/smaps"
 fi
 if [ -r "$d/limits" ];then grep -E 'Max (address space|resident set|stack size|data size)' "$d/limits";fi
 if [ -r "$d/cgroup" ];then awk -F: '$2 ~ /memory/ {print "memory_controller_present"}' "$d/cgroup";fi
done
[ "$found" = 1 ] || { echo HMI_NOT_FOUND; exit 3; }
