S=$1; P=${SPARROW_PROJ:?run through tests/gpu/run.sh}
try() { # label, config lines, url
  rm -rf $S/prof; mkdir -p $S/prof/config/sparrow $S/prof/data $S/prof/cache
  printf "[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n$2" > $S/prof/config/sparrow/config.ini
  XDG_CONFIG_HOME=$S/prof/config XDG_DATA_HOME=$S/prof/data XDG_CACHE_HOME=$S/prof/cache SPARROW_FILTERS=$P/filters SPARROW_FILTER_STORE=$S/store SPARROW_SKIP_SETUP=1 SPARROW_NEW_INSTANCE=1 $P/sparrow "$3" > $S/run.log 2>&1 & PID=$!
  python3 -c "import time;time.sleep(16)"
  W=""; for w in $(xprop -root _NET_CLIENT_LIST | grep -o '0x[0-9a-f]*'); do [ "$(xprop -id $w _NET_WM_PID 2>/dev/null | awk '{print $3}')" = "$PID" ] && W=$w; done
  web=""; for p in $(pgrep -x WebKitWebProces); do web=$p; done
  echo "$1: page area drawn $(python3 -I $S/cap.py $W $S/v | tail -1 | awk '{print $4}') | device open: $(ls -l /proc/$web/fd | grep -c /dev/dri) | copy switch: $(tr '\0' '\n' < /proc/$web/environ | grep -c FORCE_SHM=1)"
  kill $PID; wait $PID 2>/dev/null; true
}
try "default settings               " "" https://en.wikipedia.org/wiki/Linux
try "GPU on (nothing else set)      " "gpu=true\n" https://en.wikipedia.org/wiki/Linux
cp $S/v-scr.png $S/fixed.png
try "GPU on, compatibility unticked " "gpu=true\ngpu-copy=false\n" https://en.wikipedia.org/wiki/Linux
exit 0
