. $1/lib.sh; export PATH=$S/fakebin:$PATH
profile yt; rm -rf $P/data $P/config/sparrow/*; printf '[browser]\nlight-youtube=true\n' > $P/config/sparrow/config.ini
start 'https://www.youtube.com/results?search_query=linux'; pause 16; python3 -I $S/shot.py $S/y-results.png; echo "  results page: $(python3 -I $S/measure.py $PID | tail -1)"
xdotool mousemove 520 155 click 1; pause 15; echo "clicked a title -> window: $(title)"; python3 -I $S/shot.py $S/y-watch.png; echo "  watch page: $(python3 -I $S/measure.py $PID | tail -1)"
cp $P/data/sparrow/session $S/y.session
pause 1
KEEPPID=$PID; echo $PID > $S/pid
