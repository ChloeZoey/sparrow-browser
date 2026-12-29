. $1/lib.sh
profile light; rm -rf $P/data $P/config/sparrow/*; printf '[memory]\nclick-frames=true\n' > $P/config/sparrow/config.ini
got() { tail -n +$((N+1)) $S/server.log | grep '^REQ' | awk '{print $2}' | sort | tr '\n' ' '; }
go() { key ctrl+l; xdotool type "127.0.0.1:8765/$1"; key Return; pause 4; }
N=$(wc -l < $S/server.log); start $H/third; pause 30; echo "page 1 before click: [$(got)]"
xdotool mousemove 120 95 click 1; pause 3; echo "page 1 after click:  [$(got)]"
N=$(wc -l < $S/server.log); go third2; echo "page 2 same tab, before click: [$(got)] (must not contain /frame2)"
xdotool mousemove 120 95 click 1; pause 3; echo "page 2 after click: [$(got)]"
stop
