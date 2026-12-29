. $1/lib.sh
profile light; rm -rf $P/data $P/config/sparrow/*
start $H/article; pause 30; echo "normal view title: $(title)"; stop; rm $P/data/sparrow/session
printf '[127.0.0.1]\nlight=true\n' > $P/config/sparrow/sites.ini
N=$(wc -l < $S/server.log); start $H/article; pause 9; echo "light view title:  $(title) | image fetched: $(tail -n +$((N+1)) $S/server.log | grep -c article.png)"; python3 -I $S/shot.py $S/l-article.png; stop; rm $P/data/sparrow/session $P/config/sparrow/sites.ini
got() { tail -n +$((N+1)) $S/server.log | grep '^REQ' | awk '{print $2}' | sort -u | tr '\n' ' '; }
for opt in none block-third-party-scripts click-frames; do
  printf '[memory]\n%s=true\n' $opt > $P/config/sparrow/config.ini; rm -f $P/data/sparrow/session
  N=$(wc -l < $S/server.log); start $H/third; pause 9; echo "$opt: fetched [$(got)]"; python3 -I $S/shot.py $S/l-$opt.png
  if [ $opt = click-frames ]; then xdotool mousemove 120 95 click 1; pause 3; echo "  after clicking the button: fetched [$(got)]"; python3 -I $S/shot.py $S/l-clicked.png; fi
  stop
done
