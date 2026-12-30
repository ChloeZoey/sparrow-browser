#!/bin/bash
# The regression suite, on its own virtual screen (nothing appears on your desktop) with
# throwaway profiles.  tests/run-regression.sh [test names...]
# ON=debian12 tests/run-regression.sh runs it against Debian 12's libraries instead, ON=alpine
# on Alpine's (musl; see tests/alpine-env.sh).
# Output: regression-output.txt in the work folder; compare with regression/reference-output.txt.
# Needs ports 8765 and 8770 free, and a network connection for a few of the tests.
set -e
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$T")
"$T/build-env.sh" >/dev/null
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
# one run at a time builds and copies: another one could copy a half-written program
exec 8< "$PROJ/Makefile"; flock 8
make -C "$PROJ" >/dev/null
# on disk, not /tmp: a run takes gigabytes, and /tmp is often held in memory
RUNS="$HOME/.cache/sparrow-test-runs"; mkdir -p "$RUNS"
rm -rf "$RUNS"/regression.??????                     # earlier runs
W=$(mktemp -d "$RUNS/regression.XXXXXX")
cp "$T"/regression/*.sh "$T"/regression/*.py "$W/"
mkdir "$W/proj"
cp -r "$PROJ"/{sparrow,ext,filters,tools,light,icons} "$PROJ"/*.js "$W/proj/" 2>/dev/null || true
exec 8<&-
sed -i "s#@PROJ@#$PROJ#g; s#@WORK@#$W#g" "$W"/*.sh "$W"/*.py
# ON=debian12: run the program built for testers on Debian 12's own libraries (see
# release/build-prebuilt.sh), through a wrapper that makes those the whole system
if [ "$ON" = debian12 ]; then
    S="${SPARROW_BOOKWORM:-$HOME/.cache/sparrow-bookworm}/root"
    cp "$PROJ/release/prebuilt/sparrow" "$W/proj/sparrow-bin"
    cp "$PROJ/release/prebuilt/ext/sparrow-images.so" "$W/proj/ext/"
    cat > "$W/proj/sparrow" <<END
#!/bin/sh
exec bwrap --bind $S / --ro-bind $S $S --dev /dev --proc /proc --ro-bind /tmp/.X11-unix /tmp/.X11-unix \\
  --bind $W $W --ro-bind /etc/resolv.conf /etc/resolv.conf --ro-bind /etc/ssl/certs /etc/ssl/certs \\
  --setenv PATH $W/fake:/usr/bin:/bin --setenv SPARROW_NO_SANDBOX 1 --die-with-parent $W/proj/sparrow-bin "\$@"
END
    chmod +x "$W/proj/sparrow"
fi
# ON=alpine: the program built on musl by tests/alpine-env.sh build, run on Alpine (the base
# of postmarketOS). Only the browser runs there; the test tools stay on this system.
if [ "$ON" = alpine ]; then
    A="${SPARROW_ALPINE:-$HOME/.cache/sparrow-alpine}/${ALPINE:-v3.25}-x86_64"
    [ -x "$A/build/sparrow" ] || { echo "no Alpine build: run tests/alpine-env.sh build"; exit 1; }
    cp "$A/build/sparrow" "$W/proj/sparrow-bin"
    cp "$A/build/ext/sparrow-images.so" "$W/proj/ext/"
    cat > "$W/proj/sparrow" <<END
#!/bin/sh
exec bwrap --bind $A/root / --dev /dev --proc /proc --tmpfs /tmp --ro-bind /tmp/.X11-unix /tmp/.X11-unix \\
  --bind $W $W --ro-bind /etc/resolv.conf /etc/resolv.conf \\
  --setenv PATH $W/fake:/usr/bin:/bin --setenv SPARROW_NO_SANDBOX 1 --die-with-parent $W/proj/sparrow-bin "\$@"
END
    chmod +x "$W/proj/sparrow"
fi
cp "$DEV/env.sh" "$W/env.sh"
n=97            # a free screen; another run may take the same number at the same moment
while [ $n -lt 140 ]; do
    if [ ! -e /tmp/.X11-unix/X$n ] && [ ! -e /tmp/.X$n-lock ]; then
        Xvfb :$n -screen 0 ${SCREEN:-1100x750}x24 > "$W/xvfb.log" 2>&1 & XV=$!
        for i in 1 2 3 4 5 6; do            # its lock file names the one that got the number
            sleep 1; kill -0 $XV 2>/dev/null || break
            [ "$(tr -d ' ' < /tmp/.X$n-lock 2>/dev/null)" = $XV ] && break 2
        done
        kill $XV 2>/dev/null || true
    fi
    n=$((n+1))
done
export SPARROW_DISPLAY=:$n
(cd "$W" && exec python3 -I server.py > server.log 2>&1) & S1=$!
(cd "$W" && exec python3 -I server2.py > server2.log 2>&1) & S2=$!
# keep the output, logs and pictures; drop profiles, downloads and the program copy
trap 'kill $XV $S1 $S2 2>/dev/null || true; sleep 2; [ -n "$KEEP" ] || rm -rf "$W"/prof-* "$W"/shared-cache "$W"/proj' EXIT
sleep 2
kill -0 $XV && kill -0 $S1 && kill -0 $S2 || { echo "the screen or a test server did not start; see $W/*.log"; exit 1; }
list=${*:-t4 t1 t2 t3 i1 i2 f1 l1 t7 y3 sf sf3 cu2 d1 yt2 s5 s6 s8 s9 s10 s11 s12 s13 s14 s15 s16 s17 s18 s19 s20 s21 s22 post dl gate}
cd "$W"; : > app.log
printf '0.0.0.0 127.0.0.1\n' > mine2.txt            # cu2: a user's own list naming the test server
: > gate.out                                        # gate
for t in $list; do
    echo "== $t"; timeout 350 bash $t.sh "$W" 2>&1 | grep -vE 'VMware|libEGL' | head -24 || true
    # only browsers started from this work folder
    for p in $(pgrep -f "^(bwrap .*)?$W/proj/sparrow"); do kill $p 2>/dev/null || true; done
done | tee regression-output.txt
echo "CRITICAL lines: $(grep -c CRITICAL app.log)" | tee -a regression-output.txt
echo "work folder: $W"
