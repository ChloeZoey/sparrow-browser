. $1/lib.sh
profile t1; rm -f $P/data/sparrow/session $P/config/sparrow/sites.ini
start $H/ad; pause 8; echo "blocker on : $(title)"; stop; rm $P/data/sparrow/session
printf '[127.0.0.1]\nadblock=false\n' > $P/config/sparrow/sites.ini
start $H/ad; pause 8; echo "blocker off: $(title)"; stop; rm $P/data/sparrow/session $P/config/sparrow/sites.ini

profile t2; rm -rf $P/data
start $H/popup; pause 25; xdotool mousemove 300 300 click 1; pause 1; echo "popup open, title: $(title)"; pause 4; echo "popup closed: $(title)"; stop

rm $P/data/sparrow/session; printf '[browser]\nmax-live-tabs=1\n' > $P/config/sparrow/config.ini
start $H/one $H/two $H/three; pause 8; echo "3 tabs, web processes=$(procs) title=$(title)"
key ctrl+Next; pause 3; echo "switched: web processes=$(procs) title=$(title)"
key ctrl+w; pause 2; echo "closed one: title=$(title) procs=$(procs)"
key ctrl+l; xdotool type '127.0.0.1:8765/typed'; key Return; pause 3; echo "typed address: $(title)"
key ctrl+t; pause 2; echo "new tab: $(title) procs=$(procs)"
stop; echo "session:"; sed 's/^/   /' $P/data/sparrow/session

rm $P/data/sparrow/session
start $H/form; pause 6; xdotool mousemove 40 90 click 1; xdotool type secret; pause 1
key ctrl+t; pause 2; key ctrl+l; xdotool type '127.0.0.1:8765/other'; key Return; pause 3; echo "after password: web processes=$(procs) (expect 2)"; stop
