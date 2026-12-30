# Runs as the first process of the small computer (see small.sh)
export PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LANG=C.UTF-8; cd /; . /share/settings
exec >>/share/out 2>&1 </dev/null
mkdir -p /dev/pts /dev/shm; mount -t devpts d /dev/pts; mount -t tmpfs s /dev/shm; mount -t tmpfs r /run
chmod 1777 /tmp /dev/shm; mkdir -p /run/user/1000 /run/fb /tmp/.X11-unix; chmod 1777 /tmp/.X11-unix; chown 1000 /run/user/1000 /run/fb; chmod 700 /run/user/1000
echo small > /proc/sys/kernel/hostname; echo 1 > /proc/sys/vm/oom_dump_tasks
case $SWAP in
    zram) for m in /mods/*; do /share/busybox insmod $m; done; echo lz4 > /sys/block/zram0/comp_algorithm; echo $((MB / 2))M > /sys/block/zram0/disksize
          mkswap /dev/zram0 >/dev/null; swapon -p 100 /dev/zram0; echo 100 > /proc/sys/vm/swappiness;;
    disk) mkswap /dev/vdb >/dev/null; swapon /dev/vdb;;
esac
now() { local a; read a _ < /proc/uptime; echo ${a%.*}; }
as_user() { env -i PATH=/usr/bin:/bin HOME=/home/u LANG=C.UTF-8 XDG_RUNTIME_DIR=/run/user/1000 DISPLAY=:0 $VARS setpriv --reuid 1000 --regid 1000 --clear-groups "$@"; }
x() { DISPLAY=:0 timeout 60 xdotool "$@" 2>/dev/null; }
title() { x search --onlyvisible --name 'Sparrow$' getwindowname | tail -1; }
mi() { awk -v k="$1:" '$1==k{printf "%d", $2/1024}' /proc/meminfo; }
kills() { awk '$1=="oom_kill"{print $2}' /proc/vmstat; }
faults() { awk '$1=="pgmajfault"{print $2}' /proc/vmstat; }
pss() { local p s=0 n; for p in $(pgrep 'sparrow|WebKit'); do n=$(awk '/^Pss:/{print $2}' /proc/$p/smaps_rollup 2>/dev/null); s=$((s + ${n:-0})); done; echo $((s / 1024)); }
state() { echo "$(mi MemAvailable) MB free of $(mi MemTotal), swap used $(( $(mi SwapTotal) - $(mi SwapFree) )) MB, Sparrow $(pss) MB, killed for lack of memory: $(kills), reads from disk: $(faults), waiting $(awk '/^some/{print $3}' /proc/pressure/memory 2>/dev/null)"; }
shot() { cp /run/fb/Xvfb_screen0 /share/$1.xwd; }
wait_title() { local i a=$(now); for i in $(seq $(($2 * 2))); do case "$(title)" in $1) echo "$(( $(now) - a ))"; return 0;; esac; [ $i -gt 20 ] && ! alive && break; sleep 0.5; done; echo "over $(( $(now) - a ))"; return 1; }
alive() { pgrep -x 'sparrow(-bin)?' >/dev/null; }
start_x() { as_user Xvfb :0 -screen 0 ${SCREEN}x24 -fbdir /run/fb -nolisten tcp >/dev/null 2>&1 & for i in $(seq 60); do [ -e /tmp/.X11-unix/X0 ] && break; sleep 0.5; done; sleep 1; as_user openbox >/dev/null 2>&1 & sleep 3; }
sparrow() { as_user env SPARROW_SKIP_SETUP=${SKIP-1} SPARROW_NO_TEST_OFFER=1 dbus-run-session -- /opt/sparrow/sparrow "$@" >>/share/log 2>&1 & SPARROW=$!; }
# settled SECONDS: waits until the processor has been idle (all of its cores) for 3 seconds, at most SECONDS
settled() { local a=$(now) i0 i1 q=0; while [ $(( $(now) - a )) -lt $1 ] && [ $q -lt 3 ]; do i0=$(awk '/^cpu /{print $5}' /proc/stat); sleep 1; i1=$(awk '/^cpu /{print $5}' /proc/stat); [ $((i1 - i0)) -gt $((85 * $(nproc))) ] && q=$((q + 1)) || q=0; done; echo $(( $(now) - a )); }
[ -d /share/new ] && cp -r /share/new/. /opt/sparrow/ && sync && echo 3 > /proc/sys/vm/drop_caches
start_x; . /share/do.sh
sync; mount -o remount,ro / 2>/dev/null; sync; echo o > /proc/sysrq-trigger; sleep 20
