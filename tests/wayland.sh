#!/bin/bash
# Sparrow under phoc, the compositor of Phosh (postmarketOS's phone desktop), with no screen:
# wlroots' headless output at 720x1440 and scale 2, like a phone, inside the Alpine root of
# tests/alpine-env.sh (run "tests/alpine-env.sh build" first). Takes pictures with grim:
#   wl-sparrow.png   Sparrow just started (it should show the phone layout)
#   wl-mpv.png       mpv's default video output playing a test picture
#   wl-wlshm.png     mpv's shared-memory output (wlshm), which failed here in December 2026
# Prints where they are. ALPINE=v3.24 for the older root.
set -e
T=$(cd "$(dirname "$0")" && pwd)
V=${ALPINE:-v3.25}; B="${SPARROW_ALPINE:-$HOME/.cache/sparrow-alpine}/$V-x86_64"
[ -x "$B/build/sparrow" ] || { echo "no Alpine build: run tests/alpine-env.sh build"; exit 1; }
O="$B/build/wayland"; rm -rf "$O"; mkdir -p "$O"
printf '[output:HEADLESS-1]\nmode = 720x1440\nscale = 2\n' > "$O/phoc.ini"
cat > "$O/inner.sh" <<'END'
O=/build/wayland
export SPARROW_NO_SANDBOX=1 SPARROW_SKIP_SETUP=1 SPARROW_NO_TEST_OFFER=1 GDK_BACKEND=wayland
export XDG_CONFIG_HOME=$O/c XDG_DATA_HOME=$O/d XDG_CACHE_HOME=$O/k
/build/sparrow about:blank > $O/sparrow.log 2>&1 & p=$!
sleep 15
grim $O/wl-sparrow.png && echo "Sparrow: picture taken"
kill -0 $p 2>/dev/null && echo "Sparrow: still running" || echo "Sparrow: NOT running"
kill $p; sleep 1
for vo in default wlshm; do
    opt=; [ $vo = wlshm ] && opt=--vo=wlshm
    mpv $opt --length=2 av://lavfi:testsrc=duration=3:size=320x240 > $O/mpv-$vo.log 2>&1 & m=$!
    sleep 1.5; grim $O/wl-$( [ $vo = default ] && echo mpv || echo wlshm ).png
    wait $m; echo "mpv ($vo output): exit $?, $(grep -c 'V: ' $O/mpv-$vo.log) progress lines"
done
END
"$T/alpine-env.sh" run sh -c 'mkdir -p /tmp/rt && chmod 700 /tmp/rt
    export XDG_RUNTIME_DIR=/tmp/rt WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=1
    timeout 90 phoc -C /build/wayland/phoc.ini -E "sh /build/wayland/inner.sh" 2> /build/wayland/phoc.log'
echo "pictures and logs: $O"
