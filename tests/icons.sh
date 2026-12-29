#!/bin/bash
# Pictures of the toolbar, main menu, site settings and the settings side bar with KDE's Breeze icons, on a virtual
# screen. Breeze has some icons only in larger sizes, which showed as uneven icons.
#   tests/icons.sh [program]          THEME=Adwaita tests/icons.sh for the usual GNOME icons
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$T"); BIN=${1:-$PROJ/sparrow}
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
B=$DEV/breeze
if [ ! -d "$B/root/usr/share/icons/breeze" ]; then
    mkdir -p "$B/debs" "$B/root"; (cd "$B/debs" && apt-get download kf6-breeze-icon-theme)
    dpkg-deb -x "$B"/debs/kf6-breeze-icon-theme_*.deb "$B/root"
fi
RUNS="$HOME/.cache/sparrow-test-runs"; mkdir -p "$RUNS"; rm -rf "$RUNS"/icons.??????
W=$(mktemp -d "$RUNS/icons.XXXXXX"); P=$W/prof
mkdir -p $P/config/sparrow $P/config/gtk-3.0 $P/data $P/cache
printf '[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n' > $P/config/sparrow/config.ini
printf '[Settings]\ngtk-icon-theme-name=%s\ngtk-application-prefer-dark-theme=true\n' "${THEME:-breeze-dark}" > $P/config/gtk-3.0/settings.ini
n=130; while [ -e /tmp/.X11-unix/X$n ]; do n=$((n+1)); done
Xvfb :$n -screen 0 1100x750x24 > "$W/xvfb.log" 2>&1 & XV=$!; export DISPLAY=:$n
mkdir -p "$W/site"; echo '<title>test page</title><h1>test page</h1>' > "$W/site/index.html"
python3 -I -m http.server 8791 -b 127.0.0.1 -d "$W/site" > "$W/server.log" 2>&1 & SRV=$!
trap 'kill $XV $PID $SRV 2>/dev/null; sleep 1; rm -rf "$P"' EXIT
pause() { python3 -c "import time;time.sleep($1)"; }; pause 1
shot() { python3 -I "$T/regression/shot.py" "$W/$1.png"; }
env XDG_CONFIG_HOME=$P/config XDG_DATA_HOME=$P/data XDG_CACHE_HOME=$P/cache GTK_THEME=Adwaita:dark \
    XDG_DATA_DIRS="$B/root/usr/share:/usr/local/share:/usr/share" SPARROW_SKIP_SETUP=1 \
    SPARROW_NEW_INSTANCE=1 "$BIN" http://127.0.0.1:8791/ > $W/app.log 2>&1 & PID=$!
pause 14
shot toolbar
xdotool mousemove 982 17 click 1; pause 2; shot menu; xdotool key Escape; pause 1
xdotool mousemove 948 17 click 1; pause 2; shot shield
xdotool key Up Up Return; pause 3; shot site
# open "More" in the site window (positions fit this test page)
W2=$(xdotool search --name 'Settings for this site' | head -1)
[ -n "$W2" ] && { xdotool windowmove $W2 0 0 windowsize $W2 420 700; pause 1; xdotool mousemove 145 338 click 1; pause 2; shot site-more; }
[ -n "$W2" ] && { xdotool windowactivate $W2 2>/dev/null; xdotool key --window $W2 Escape; pause 1; }
# the settings window's side bar
xdotool mousemove 982 17 click 1; pause 2; xdotool key Up Up Return; pause 4
W3=$(xdotool search --name '^Sparrow settings$' | head -1)
[ -n "$W3" ] && { xdotool windowmove $W3 0 0; pause 1; shot settings; }
echo "pictures: $W | critical lines: $(grep -c CRITICAL $W/app.log)"
