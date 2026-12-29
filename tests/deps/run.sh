#!/bin/bash
# The missing-dependency question and the launcher, against pretend Debian, Fedora and
# postmarketOS (Alpine) systems. Prints what was run; pictures go in the work folder it names.
. "$(dirname "$0")/lib.sh"
ran() { sed "s#$W#W#g" $W/$1.log; }
echo "== debian: certs, mpv, gstreamer missing; password accepted, everything installs"
fake_system debian certs mpv gst
fake_pkexec 0 etc/ssl/certs/ca-certificates.crt usr/bin/mpv usr/lib/x86_64-linux-gnu/gstreamer-1.0/libgstplayback.so usr/lib/x86_64-linux-gnu/gstreamer-1.0/libgstautodetect.so
profile a; start; shot a1-ask; click 44 166 1; shot a2-installing; pause 4; shot a3-done; ran pkexec
click 170 81 5; shot a4-restarted; stop      # the Restart Sparrow button
echo "== fedora: mpv and python missing; password dialog dismissed (126)"
fake_system fedora mpv python; fake_pkexec 126; profile b; start; shot b1-ask; click 44 149 6; shot b2-still; ran pkexec
echo "terminal opened: $(grep -c . $W/terminal.log)"; stop
echo "== fedora: no password agent (127): falls back to a terminal"
fake_system fedora mpv; fake_pkexec 127; profile c; start; shot c1-ask; click 44 132 6; shot c2-terminal; ran pkexec; ran terminal; stop
echo "== optional only: Don't ask again is kept"
fake_system debian mpv; fake_pkexec 0; profile d; start; shot d1-ask; click 230 132 2; shot d2-gone; stop
cat $P/data/sparrow/dependencies.ini; start; shot d3-restart; stop
echo "== image-based Fedora: command shown, nothing run"
fake_system fedora mpv; mkdir -p $SYS/run; touch $SYS/run/ostree-booted; fake_pkexec 0; profile e; start; shot e1; stop; echo "pkexec calls: $(grep -c . $W/pkexec.log)"
echo "== postmarketos: mpv and gstreamer missing, no sudo; password accepted"
fake_system alpine mpv gst sudo
fake_pkexec 0 usr/bin/mpv usr/lib/gstreamer-1.0/libgstplayback.so usr/lib/gstreamer-1.0/libgstautodetect.so
profile g; start; shot g1-ask; click 44 149 1; shot g2-installing; pause 4; shot g3-done; ran pkexec; stop
echo "== postmarketos: no password agent (127): a terminal, with doas"
fake_system alpine mpv sudo; fake_pkexec 127; profile h; start; shot h1-ask; click 44 132 6; shot h2-terminal; ran pkexec; ran terminal; stop
echo "== nothing missing"
fake_system debian; profile f; start; shot f1; stop

echo "== launcher, libraries present"
export SPARROW_BIN=$W/bin/real; printf '#!/bin/sh\necho "program started with: $*"\n' > $SPARROW_BIN; chmod +x $SPARROW_BIN
L="$PROJ/tools/sparrow-launcher.sh"
mkdir -p $W/libs; touch $W/libs/libwebkit2gtk-4.1.so.0 $W/libs/libgtk-3.so.0 $W/libs/libsoup-3.0.so.0
SPARROW_LIBDIRS=$W/libs sh $L one two
for fam in debian fedora alpine; do
    echo "== launcher, $fam, webkit and soup missing, accepted"
    rm -f $W/libs/libwebkit* $W/libs/libsoup*
    printf 'ID=%s\n' $fam > $W/os
    fake_pkexec 0; printf '#!/bin/sh\nprintf "[%%s]" "$@" >> %s/pkexec.log\necho >> %s/pkexec.log\ntouch %s/libs/libwebkit2gtk-4.1.so.0 %s/libs/libsoup-3.0.so.0\n' $W $W $W $W > $W/bin/pkexec
    for d in zenity kdialog; do printf '#!/bin/sh\nexit 0\n' > $W/bin/$d; chmod +x $W/bin/$d; done
    PATH=$W/bin:$PATH SPARROW_LIBDIRS=$W/libs SPARROW_OS_RELEASE=$W/os sh $L page < /dev/null 2>&1; ran pkexec
done
echo "== launcher, refused"
rm -f $W/libs/libwebkit*; : > $W/pkexec.log
printf '#!/bin/sh\nexit 1\n' > $W/bin/zenity
PATH=$W/bin:$PATH SPARROW_LIBDIRS=$W/libs SPARROW_OS_RELEASE=$W/os sh $L < /dev/null; echo "exit $? | pkexec calls: $(grep -c . $W/pkexec.log)"
echo "== launcher, the real library folders of this computer"
env -u SPARROW_LIBDIRS dash $L real-folders
echo "CRITICAL lines: $(grep -c CRITICAL $W/app.log)"
echo "pictures: $W"
