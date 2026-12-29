#!/bin/bash
# Checks the testers' zip: that install.sh takes the compiled program (or compiles when asked)
# using a pretend sudo that installs nothing and copies Sparrow into a work folder; then that
# the compiled program starts and loads a page on Debian 12's own libraries.
#   release/make-zip.py first, then: tests/package.sh
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$T")
DEV="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"; . "$DEV/env.sh"
S="${SPARROW_BOOKWORM:-$HOME/.cache/sparrow-bookworm}/root"
ZIP=$(ls -t "$PROJ"/release/sparrow-test-*.zip | head -1)
RUNS="$HOME/.cache/sparrow-test-runs"; mkdir -p "$RUNS"; rm -rf "$RUNS"/package.??????
W=$(mktemp -d "$RUNS/package.XXXXXX"); mkdir -p "$W/bin" "$W/site"
python3 -I -m zipfile -e "$ZIP" "$W/x"; D=$W/x/sparrow
echo "zip: ${ZIP##*/}"
cat > "$W/bin/sudo" <<END
#!/bin/sh
if [ "\$1" = make ]; then exec "\$@" PREFIX=$W/pfx DESTDIR=$W/dest; fi
echo "sudo \$*" >> $W/sudo.log
END
chmod +x "$W/bin/sudo"
try() { rm -rf "$W/pfx" "$W/dest"; : > "$W/sudo.log"
    PATH="$W/bin:$PATH" sh "$D/install.sh" $1 > "$W/install.log" 2>&1; local r=$?
    echo "== install.sh $1: exit $r | compiled here: $(grep -c '^Building' $W/install.log) | installed: $(cd $W/dest$W/pfx 2>/dev/null && ls bin lib/sparrow | grep -c sparrow)"
    head -3 "$W/sudo.log" | cut -c1-200; }
try ""
cmp -s "$D/sparrow" "$W/dest$W/pfx/bin/sparrow-bin" && echo "installed program is the one in the zip"
try --build

echo "== the compiled program on Debian 12"
python3 -I -m zipfile -e "$ZIP" "$W/y"; D=$W/y/sparrow; chmod +x "$D/sparrow"
[ -d "$S" ] || { echo "no Debian 12 tree: run release/build-prebuilt.sh"; exit 1; }
echo '<title>hello from bookworm</title><h1>It works on Debian 12</h1>' > "$W/site/index.html"
python3 -I -m http.server 8792 -b 127.0.0.1 -d "$W/site" > "$W/server.log" 2>&1 & SRV=$!
n=150; while [ -e /tmp/.X11-unix/X$n ]; do n=$((n+1)); done
Xvfb :$n -screen 0 1100x750x24 > "$W/xvfb.log" 2>&1 & XV=$!
trap 'kill $XV $SRV ${PID:-} 2>/dev/null; sleep 1; rm -rf "$W/x" "$W/y" "$W/dest" "$W/home"' EXIT
mkdir -p "$W/home"
# a root made of Debian 12's files only. The steps a real installation does when packages
# are set up are done inside it first.
deb12() { bwrap --bind "$S" / --ro-bind "$S" "$S" --dev /dev --proc /proc --tmpfs /tmp \
    --ro-bind /tmp/.X11-unix /tmp/.X11-unix --bind "$W" "$W" --clearenv --setenv PATH /usr/bin:/bin \
    --setenv HOME "$W/home" --setenv DISPLAY :$n --setenv SPARROW_NO_SANDBOX 1 \
    --setenv SPARROW_SKIP_SETUP 1 --setenv SPARROW_NEW_INSTANCE 1 --die-with-parent "$@"; }
d=/usr/lib/x86_64-linux-gnu
{ true
  deb12 $d/glib-2.0/gio-querymodules $d/gio/modules
  deb12 $d/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas
  deb12 /usr/bin/update-mime-database /usr/share/mime
  deb12 $d/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders --update-cache
  deb12 /usr/bin/fc-cache; } > "$W/setup.log" 2>&1
echo "system: libraries from Debian 12 | $(ls $S/usr/share/doc | grep -c .) packages | WebKitGTK $(zcat $S/usr/share/doc/libwebkit2gtk-4.1-0/changelog.Debian.gz | head -1)"
echo "libraries missing there: $(deb12 ldd -r "$D/sparrow" 2>&1 | grep -cE 'not found|undefined symbol')"
deb12 "$D/sparrow" http://127.0.0.1:8792/ > "$W/app.log" 2>&1 & PID=$!
# the page opens once the block lists are prepared: 10 s, or minutes on a slow or busy computer
for i in $(seq 90); do grep -q 'GET / ' "$W/server.log" && break; sleep 2; done; sleep 4
echo "window title: $(DISPLAY=:$n xdotool search --name ' - Sparrow$' getwindowname 2>/dev/null | head -1) | still running: $(kill -0 $PID 2>/dev/null && echo yes || echo NO) | page requests: $(grep -c 'GET / ' $W/server.log) | page crashes: $(grep -c 'page process stopped' $W/app.log)"
DISPLAY=:$n python3 -I "$T/regression/shot.py" "$W/bookworm.png"
grep -iE 'critical|error|symbol|fail' "$W/app.log" | head -6
echo "pictures and logs: $W"
