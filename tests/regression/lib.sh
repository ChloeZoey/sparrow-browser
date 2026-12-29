S=@WORK@; . $S/env.sh; export DISPLAY=${SPARROW_DISPLAY:-:99} SPARROW_NEW_INSTANCE=1
H=http://127.0.0.1:8765
pause() { python3 -c "import time;time.sleep($1)"; }
profile() { P=$S/prof-$1; mkdir -p $P/config/sparrow $P/dl
  export XDG_CONFIG_HOME=$P/config XDG_DATA_HOME=$P/data XDG_CACHE_HOME=$S/shared-cache
  echo "XDG_DOWNLOAD_DIR=\"$P/dl\"" > $P/config/user-dirs.dirs; }
export SPARROW_SKIP_SETUP=${SPARROW_SKIP_SETUP-1}
export SPARROW_NO_TEST_OFFER=1
start() { rm -rf $XDG_CACHE_HOME/sparrow/WebKitCache; env -u LD_LIBRARY_PATH @WORK@/proj/sparrow "$@" >> $S/app.log 2>&1 & PID=$!; }
stop() { kill $PID 2>/dev/null; wait $PID 2>/dev/null; pause 1; }
title() { xdotool search --name ' - Sparrow$' getwindowname 2>/dev/null | head -1; }
key() { xdotool search --name ' - Sparrow$' windowfocus 2>/dev/null; xdotool key "$@"; }
procs() { python3 -I $S/measure.py $PID | grep -c WebKitWebProces; }
H2=http://127.0.0.1:8770
