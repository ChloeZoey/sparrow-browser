. $1/lib.sh; profile sf; : > $P/config/sparrow/config.ini
bad() { tail -n +$((N+1)) $S/server.log | grep -c '^REQ /bad'; }
rm -f $P/data/sparrow/session; N=$(wc -l < $S/server.log); start http://localhost:8765/bad; pause 9; echo "opened directly: $(title | cut -c1-45) | reached: $(bad)"
xdotool mousemove 190 458 click 1; pause 1; python3 -I $S/shot.py $S/sf-a.png; stop
rm -f $P/data/sparrow/session; start $H/one; pause 8; key ctrl+l; xdotool type 'localhost:8765/bad'; key Return; pause 3; echo "typed in bar (as https): $(title | cut -c1-45)"; key ctrl+l; xdotool type 'http://localhost:8765/bad'; key Return; pause 3; echo "typed in bar: $(title | cut -c1-45)"; python3 -I $S/shot.py $S/sf-b.png; stop
rm -f $P/data/sparrow/session; start $H/one; pause 6; key ctrl+l; xdotool type 'http://127.0.0.1:8765/framer'; key Return; pause 3; echo "frame page after another page: $(title | cut -c1-45)"; stop
