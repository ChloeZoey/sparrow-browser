. $1/lib.sh; profile cu2; : > $P/config/sparrow/config.ini
bad() { tail -n +$((N+1)) $S/server.log | grep -c '^REQ /bad'; }
python3 -I @PROJ@/tools/make-filters.py -o $P/data/sparrow/custom --custom t1 $S/mine2.txt
printf '[t1]\nsource=%s/mine2.txt\nenabled=true\n' $S > $P/config/sparrow/custom-lists.ini
rm -f $P/data/sparrow/session; N=$(wc -l < $S/server.log); start http://127.0.0.1:8765/bad; pause 12; echo "opened directly: $(title | cut -c1-40) | reached: $(bad)"
xdotool mousemove 264 445 click 1; pause 3; echo "  go back -> $(title | cut -c1-40) | $(tail -1 $P/data/sparrow/session)"; stop
rm -f $P/data/sparrow/session; N=$(wc -l < $S/server.log); start http://127.0.0.1:8765/bad; pause 9; xdotool mousemove 478 445 click 1; pause 4; echo "  open it anyway -> $(title | cut -c1-40) | reached: $(bad)"; python3 -I $S/shot.py $S/cu-after.png; stop
