. $1/lib.sh; profile ytbug2
mine() { printf '[www.youtube.com]\nlight=true\nmobile=true\n[m.youtube.com]\nmobile=false\nlight=false\n' > $P/config/sparrow/sites.ini; }
printf '[browser]\ndark=true\n[memory]\nclick-frames=true\n' > $P/config/sparrow/config.ini
ok=0; bad=0
check() { t=$(title); u=$(tail -1 $P/data/sparrow/session); case "$t" in 'YouTube (simple)'*) ok=$((ok+1)); r=light;; *) python3 -I $S/shot.py $S/yt-p.png; r="title=$t";; esac; echo "   $1: $r | ${u:0:60}"; }
go() { key ctrl+l; xdotool type "$1"; key Return; pause ${2:-8}; }
search() { xdotool mousemove 400 106 click 1; pause 0.3; key ctrl+a; xdotool type "$1"; key Return; pause 8; }
mine; rm -f $P/data/sparrow/session; start $H/one; pause 8
go youtube.com 10; check "typed youtube.com"
for q in linux debian antix sparrow; do search $q; check "search '$q' from the light page"; done
go m.youtube.com; check "typed m.youtube.com"
go 'https://www.youtube.com/watch?v=CwRZF1h-8CI'; check "a video page"
key alt+Left; pause 8; check "back"
go 'youtu.be/CwRZF1h-8CI'; check "short youtu.be link"
stop
echo "--- after a full visit leaves a service worker"
printf '[www.youtube.com]\nlight=false\n' > $P/config/sparrow/sites.ini; rm -f $P/data/sparrow/session; start 'https://www.youtube.com/results?search_query=linux'; pause 25; go 'https://www.youtube.com/' 15; echo "   full visit: $(title | cut -c1-40)"; stop
mine; rm -f $P/data/sparrow/session; start https://www.youtube.com/; pause 14; check "reopened"
search linux; check "search"; search debian; check "search again"
stop
echo "light view shown $ok times"
