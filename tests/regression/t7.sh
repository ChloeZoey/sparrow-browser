. $1/lib.sh
profile t7; rm -rf $P/data $P/config/sparrow/*; 
start $H/cookie; pause 30; echo "option off (default): $(title) | compiled annoy sets: $(ls $S/shared-cache/sparrow/filters | grep -c annoy)"
xdotool mousemove 737 16 click 1; pause 1; python3 -I $S/shot.py $S/menu.png; key Escape; stop
rm $P/data/sparrow/session; printf '[browser]\nhide-annoyances=true\n' > $P/config/sparrow/config.ini
start $H/cookie; pause 20; echo "option on at startup: $(title) | compiled annoy sets: $(ls $S/shared-cache/sparrow/filters | grep -c annoy)"; stop
rm $P/data/sparrow/session; printf '[127.0.0.1]\nannoyances=false\n' > $P/config/sparrow/sites.ini
start $H/cookie; pause 8; echo "on, but off for this site: $(title)"; stop
rm $P/data/sparrow/session $P/config/sparrow/sites.ini; rm -rf $P/cache; : > $P/config/sparrow/config.ini
start $H/cookie; pause 30; echo "before menu toggle: $(title)"
xdotool mousemove 737 16 click 1; pause 1; python3 -I $S/shot.py $S/menu.png
