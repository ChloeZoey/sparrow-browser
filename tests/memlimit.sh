#!/bin/bash
# Sparrow under a hard memory limit with no swap, as a small computer would be: real sites
# opened one after another in one tab. Needs the network and a systemd user session.
#   LIMIT=512M tests/memlimit.sh [program]     (any variable set here reaches the program)
# For each site: whether it loaded (window title), whether a page process was killed, and the
# memory of all browser processes (PSS, MB). Ends with the cgroup's count of out-of-memory kills.
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$T"); BIN=${1:-$PROJ/sparrow}
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
K="$HOME/.cache/sparrow-test-runs"; mkdir -p "$K"
W=$(mktemp -d "$K/memlimit.XXXXXX"); P=$W/prof
mkdir -p $P/config/sparrow $P/data $P/cache
printf '[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n' > $P/config/sparrow/config.ini
n=160; while [ -e /tmp/.X11-unix/X$n ]; do n=$((n+1)); done
Xvfb :$n -screen 0 1100x750x24 > "$W/xvfb.log" 2>&1 & XV=$!; export DISPLAY=:$n
trap 'kill $XV 2>/dev/null; [ -n "$PID" ] && kill $PID 2>/dev/null; sleep 1; rm -rf "$P"' EXIT
sleep 1
export XDG_CONFIG_HOME=$P/config XDG_DATA_HOME=$P/data XDG_CACHE_HOME=$P/cache SPARROW_SKIP_SETUP=1 \
       SPARROW_NEW_INSTANCE=1 SPARROW_NO_TEST_OFFER=1
# the block lists are compiled first, without the limit: that is not what is measured
"$BIN" about:blank > "$W/app.log" 2>&1 & PID=$!
for i in $(seq 120); do [ -n "$(ls $P/cache/sparrow/filters 2>/dev/null)" ] && break; sleep 1; done
sleep 10; kill $PID; wait $PID 2>/dev/null; PID=

unit=sparrow-memlimit-$$
systemd-run --user --scope -q --unit=$unit -p MemoryMax=${LIMIT:-512M} -p MemorySwapMax=0 -p OOMPolicy=continue \
    "$BIN" about:blank >> "$W/app.log" 2>&1 & PID=$!
sleep 6
CG=/sys/fs/cgroup$(sed -n 's/^0:://p' /proc/$PID/cgroup)
title() { xdotool search --name ' - Sparrow$' getwindowname 2>/dev/null | head -1; }
for url in ${SITES:-https://en.wikipedia.org/wiki/Linux https://www.bbc.com/news https://www.theguardian.com/international https://mastodon.social/explore https://www.youtube.com/}; do
    xdotool search --name 'Sparrow$' windowfocus 2>/dev/null; xdotool key ctrl+l; sleep 0.5
    xdotool type --delay 15 "$url"; xdotool key Return
    sleep ${WAIT:-35}
    kills=$(grep -s '^oom_kill ' $CG/memory.events | cut -d' ' -f2)
    pss=$(python3 -I "$T/perf-sample.py" $PID | python3 -c 'import json,sys; print(json.load(sys.stdin)["pss"])' 2>/dev/null)
    echo "$url | title: $(title | cut -c1-60) | PSS ${pss:-gone} MB | out-of-memory kills so far: ${kills:-?}"
done
echo "peak memory of the whole group: $(( $(cat $CG/memory.peak 2>/dev/null || echo 0) / 1048576 )) MB"
echo "page process ended by the system: $(grep -c 'a page process stopped' $W/app.log)"
