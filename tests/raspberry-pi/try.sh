#!/bin/bash
# Runs ON the emulated Pi (copy it there): try.sh NAME SECONDS [Sparrow's arguments]
# Starts Sparrow on a virtual screen, waits for a title that begins with $WANT, waits $AFTER more
# seconds, and leaves a picture in ~/t/NAME/shot.png and the memory of each part on the screen.
# Needs: sudo apt-get install -y --no-install-recommends xvfb xdotool imagemagick dbus-x11 openbox
# KEEP=1 keeps the profile (~/keep) for the next time; STAY=1 leaves Sparrow running.
n=$1; secs=$2; shift 2; W=~/t/$n; rm -rf $W; mkdir -p $W/home
pgrep Xvfb >/dev/null || { setsid Xvfb :7 -screen 0 1024x700x24 -nolisten tcp >/dev/null 2>&1 & sleep 3; DISPLAY=:7 setsid openbox >/dev/null 2>&1 & sleep 1; }
pgrep -f 'http.server 8800' >/dev/null || { mkdir -p ~/www; cd ~/www; setsid python3 -m http.server 8800 --bind 127.0.0.1 >/dev/null 2>&1 & sleep 2; }
cd ~; export DISPLAY=:7
[ "$KEEP" ] && HOMEDIR=~/keep || HOMEDIR=$W/home; mkdir -p $HOMEDIR
t0=$(date +%s.%N)
env HOME=$HOMEDIR SPARROW_SKIP_SETUP=1 SPARROW_NEW_INSTANCE=1 $VARS dbus-run-session -- ${BIN:-sparrow} "$@" > $W/log 2>&1 &
P=$!; w=
for i in $(seq $((secs*2))); do w=$(xdotool search --name ' - Sparrow$' getwindowname 2>/dev/null | head -1); case $w in "${WANT:-?}"*) break;; esac; sleep 0.5; done
echo "$n: window '$w' after $(python3 -c "import time;print(round(time.time()-$t0,1))") s"
sleep ${AFTER:-3}; import -window root $W/shot.png
for p in $(pgrep -f 'sparrow-bin|WebKitWebProcess|WebKitNetworkProcess|bwrap'); do sudo awk -v n=$(cat /proc/$p/comm) '/^Pss:/{p+=$2}/^SwapPss:/{s+=$2}END{if(p)printf "  %s %d MB (swap %d)\n",n,p/1024,s/1024}' /proc/$p/smaps_rollup; done
[ "$STAY" ] || { kill $(pgrep -f sparrow-bin) 2>/dev/null; sleep 2; }
grep -viE 'dbus|at-spi|^$' $W/log | head -8 | cut -c1-200
