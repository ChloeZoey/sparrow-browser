# in the cage of window.sh: inside.sh WORK-FOLDER PICTURES PROJECT PART
D=$1; PIC=$2; PROJ=$3; T=$PROJ/tests/update
export PATH=/usr/bin:/bin; . "$DEVENV"
mkdir -p /tmp/.X11-unix; Xvfb :50 -screen 0 $([ $4 = phone ] && echo 360x720 || echo 1000x700)x24 > "$D/xvfb.log" 2>&1 & export DISPLAY=:50
export HOME=$D/home XDG_CONFIG_HOME=$D/home/.config XDG_DATA_HOME=$D/home/.local/share XDG_CACHE_HOME=$D/home/.cache
export SPARROW_SKIP_SETUP=1 SPARROW_NEW_INSTANCE=1 SPARROW_NO_TEST_OFFER=1 SPARROW_NO_SANDBOX=1 SPARROW_CHECK_SECONDS=3 NO_AT_BRIDGE=1
export SPARROW_UPDATE_SITE=http://127.0.0.1:8771 PATH=$D/bin:/usr/local/bin:$PATH
printf '[browser]\nlist-update=off\nrestore-session=false\nblock-dangerous=false\nblock-ads=false\nwarm-start=false\n' > "$HOME/.config/sparrow/config.ini"
echo good > "$D/kind"; python3 -I "$T/site.py" 8771 "$D/new.zip" 9.8.7 > "$D/site.log" 2>&1 &
sleep 1.5
start() { local n=$(grep -c "asked /page" "$D/site.log"); "${BIN:-/usr/local/bin/sparrow}" "${1:-http://127.0.0.1:8771/page}" >> "$D/app.log" 2>&1 & PID=$!
    for i in $(seq 90); do [ $(grep -c "asked /page" "$D/site.log") -gt $n ] && break; sleep 1; done; sleep ${2:-4}; }     # a first start prepares the block lists
stop() { kill $PID; wait $PID; sleep 0.5; } 2>/dev/null
shot() { python3 -I "$PROJ/tests/regression/shot.py" "$PIC/$1.png"; }
at() { xdotool mousemove $1 $2 click 1; sleep ${3:-1}; }
state() { sed -n "s/^$1=//p" "$HOME/.local/share/sparrow/setup.ini" 2>/dev/null; }
asked() { grep -c '/repos/' "$D/site.log"; }
installed() { cat /usr/local/share/sparrow/version; }
pkexec_is() { printf '#!/bin/sh\necho "$*" >> %s/pkexec.log\n%s\n' "$D" "$1" > "$D/bin/pkexec"; chmod +x "$D/bin/pkexec"; }
pkexec_is 'shift; exec "$@"'
. "$T/parts.sh"
PART=$4; part_$4
