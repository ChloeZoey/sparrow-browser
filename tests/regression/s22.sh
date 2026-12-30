. $1/lib.sh; profile icons22
# Site icons (site-icon.h): each kind of picture, and those that must not be used. green: the page's own icon,
# blue: the site's /favicon.ico instead, none: no icon.
# login: green would mean that a password window is open. Two host names in turn, so none is left from the page before.
D=$P/data/sparrow; rm -rf $D; printf '[browser]\nrestore-session=false\n' > $P/config/sparrow/config.ini
wait_for() { for i in $(seq 200); do case "$(title)" in "$1"*) break;; esac; pause 0.3; done; pause ${2:-1}; }
colour() { python3 -I $S/shot.py $S/s22-$1.png; python3 -I - $S/s22-$1.png <<'P'
import sys,zlib,struct
b=open(sys.argv[1],'rb').read(); w=struct.unpack('>I',b[16:20])[0]; n=struct.unpack('>I',b[33:37])[0]; d=zlib.decompress(b[41:41+n])
at=lambda x,y: tuple(d[y*(w*3+1)+1+x*3+i] for i in range(3))
near=lambda c: any(all(abs(p-q)<12 for p,q in zip(at(x,52),c)) for x in range(22,36))
print('green' if near((0,160,0)) else 'blue' if near((0x20,0x80,0xd0)) else 'none')
P
}
rss() { awk '/^VmHWM/{print int($2/1024)}' /proc/$PID/status 2>/dev/null; }
start "$H/icon?png"; wait_for icon 2; echo "png: $(colour png)"; before=$(rss); k=0
for c in ico icobmp gif bmp jpg webp csp othercors other svg missing login junk endless huge hugeico; do
    k=$((1-k)); [ $k = 1 ] && h=http://localhost:8765 || h=$H
    key ctrl+l; pause 0.3; xdotool type "$h/icon?$c"; key Return; wait_for "icon $c" 1.5; case $c in huge*) pause 4;; esac; echo "$c: $(colour $c)"
done
echo "an endless icon: $(grep ENDLESS $S/server.log | awk '{print ($4 < 20) ? "stopped early" : "stopped after "$4" MB"}')"
echo "most memory of the browser itself: $(( $(rss) - before < 60 ? 0 : $(rss) - before )) MB more after these"
key ctrl+l; xdotool type "$H/icon?changed"; key Return; wait_for "icon changed" 1.5; a=$(colour change1); wait_for changed 2; echo "changed by the page later: $a, then $(colour change2)"
key ctrl+l; xdotool type "http://localhost:8799/none"; key Return; wait_for "Can't" 2; echo "error page: $(colour error)"
n=$(grep -c 'PIC\|FAV' $S/server.log); key ctrl+shift+p; pause 1.5; key ctrl+l; xdotool type "$H/icon?gif"; key Return; pause 6
python3 -I $S/shot.py $S/s22-private.png; echo "private tab: icons asked for: $(( $(grep -c 'PIC\|FAV' $S/server.log) - n ))"; key ctrl+w; pause 1
key ctrl+l; xdotool type "$H/icon?png"; key Return; wait_for "icon png" 1.5; key F5; pause 2; stop; echo "after a normal end: $(ls $XDG_CACHE_HOME/sparrow/tab-icons 2>/dev/null | wc -l) kept, engine's store: $(ls -d $XDG_CACHE_HOME/sparrow/favicons 2>/dev/null | wc -l)"
