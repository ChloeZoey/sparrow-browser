. $1/lib.sh; profile sec8; : > $P/config/sparrow/config.ini; : > $P/config/sparrow/sites.ini
go() { rm -f $P/data/sparrow/session; start "$@"; pause 8; }
alive() { kill -0 $PID 2>/dev/null && echo alive || echo DEAD; }
tabs() { tail -n +2 $P/data/sparrow/session | wc -l; }
echo "### alert loop"; go $H2/alerts; for i in 1 2 3; do xdotool mousemove 500 432 click 1; pause 1; done; pause 3; echo "   after closing three: $(title | cut -c1-30) $(alive)"; python3 -I $S/shot.py $S/f-alert.png; stop
echo "### popups"; go $H2/popups; xdotool mousemove 300 200 click 1; pause 6; echo "   one click asking for 15 windows: tabs=$(tabs)"; stop
echo "### popup that closes itself still works"; go $H/popup; xdotool mousemove 300 300 click 1; pause 6; echo "   $(title)"; stop
echo "### page closing its own tab"; go $H2/closer; pause 3; echo "   $(alive) tabs=$(tabs) $(title | cut -c1-20)"; stop
echo "### unsaved form"; go $H2/unload; xdotool mousemove 100 90 click 1; xdotool type abc; pause 1; key ctrl+w; pause 2; xdotool key Escape; pause 2; key ctrl+w; pause 2; python3 -I $S/shot.py $S/f-unload.png; echo "   after Stay and a second Ctrl+W: $(alive) (should still ask)"; xdotool mousemove 588 432 click 1; pause 3; echo "   'Leave page': $(alive)"; stop
echo "### unsaved form at quitting"; go $H2/unload; key ctrl+q; pause 3; echo "   nothing typed, Ctrl+Q: $(alive)"; stop
go $H2/unload $H/two; key ctrl+Tab; pause 2; xdotool mousemove 100 90 click 1; xdotool type abc; pause 1; key ctrl+Tab; pause 2; key ctrl+q; pause 3; python3 -I $S/shot.py $S/f-quit.png; echo "   typed, other tab shown, Ctrl+Q: $(alive)"; xdotool key Escape; pause 2; echo "   Cancel: $(alive) tabs=$(tabs)"; key ctrl+q; pause 3; xdotool key alt+q; pause 3; echo "   again, Quit: $(alive) tabs saved=$(tabs)"; stop
echo "### hung page with a second tab"; go $H/one; key ctrl+t; pause 1; key ctrl+l; xdotool type "$H2/hang"; xdotool key Return; pause 25; python3 -I $S/shot.py $S/f-hang.png; key ctrl+w; pause 8; echo "   after closing it: $(alive) $(title | cut -c1-20) tabs=$(tabs) page processes=$(procs)"; for p in $(pgrep -x WebKitWebProces); do a=$(cat /proc/$p/stat | cut -d" " -f14); pause 2; b=$(cat /proc/$p/stat | cut -d" " -f14); echo "   process $p used $((b-a)) ticks in 2 s"; done; stop
