. $1/lib.sh
profile img; rm -rf $P/data $P/config/sparrow/*
got() { tail -n +$((N+1)) $S/server.log | grep -o '/i/[^ ?]*' | sed 's|/i/||' | sort | tr '\n' ' '; }
run() { printf '[browser]\nimages=%s\n' $1 > $P/config/sparrow/config.ini; rm -f $P/data/sparrow/session; N=$(wc -l < $S/server.log); start $H/img; pause ${2:-9}; echo "$1 fetched: $(got)"; python3 -I $S/shot.py $S/img-$1.png; }
run show 30; stop
run large; echo "  -> click first big image"; N=$(wc -l < $S/server.log); xdotool mousemove 150 170 click 1; pause 3; echo "  fetched on click: $(got)"; echo "  -> click image inside a link"; N=$(wc -l < $S/server.log); xdotool mousemove 150 360 click 1; pause 3; echo "  fetched on click: $(got) | still on page: $(title)"; python3 -I $S/shot.py $S/img-clicked.png
xdotool mousemove 150 360 click 1; pause 3; echo "  second click follows link: $(title)"; stop
run none; stop
printf '[127.0.0.1]\njavascript=false\n' > $P/config/sparrow/sites.ini; run large; echo "  (with page JavaScript off)"; stop
