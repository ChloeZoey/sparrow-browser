. $1/lib.sh; profile broken19
# Starts under bad conditions: a start that was cut short, damaged files, no home folder, a
# Sparrow that hangs; and an address far too long for the bar.
D=$P/data/sparrow C=$P/config/sparrow; rm -rf $D $C/*; look() { python3 -I $S/shot.py $S/s19-$1.png; }
wait_for() { for i in $(seq 60); do case "$(title)" in "$1"*) break;; esac; pause 0.3; done; pause ${2:-1}; }
kill_hard() { kill -KILL $(pgrep -f "^$S/proj/sparrow") 2>/dev/null; wait $PID 2>/dev/null; pause 1.5; }
visits() { grep -c "\"GET $1 " $S/server.log; }

start $H/second $H/long; wait_for long 2; kill_hard; a=$(visits /long)
start; pause 4; echo "cut short: tabs kept $(grep -c "$H/" $D/session), loaded again $(( $(visits /long) - a )), in front: $(title)"; look short; stop
start; pause 3; stop; echo "after a normal end no note is left: $(ls $XDG_CACHE_HOME/sparrow/starting 2>/dev/null | wc -l)"

printf 'https://a.example/\tFirst\t\t1\n\0\0\0\0\nhttps://b.example/\tSecond\t\t1\nhttps://c.example/\tTh\377ird\t\t1\nhttps://d.example/\tFourth\t\t1\n' > $D/bookmarks
printf '[browser]\nrestore-session=false\ndark=true\n@@@ [brow\nblock-ads=true\n' > $C/config.ini
start $H/long; wait_for long 2; look damaged; key ctrl+d; pause 1.5; key Escape; pause 0.5
echo "bookmarks after saving: $(cut -f2 $D/bookmarks | tr '\n' ' ')| kept as it was: $(tr -d '\0' < $D/bookmarks.damaged | grep -ac example) lines; settings kept: $(ls $C | grep -c damaged)"; stop; rm -f $C/config.ini* $D/bookmarks*

: > $P/file; for home in $P/file/none relative $P/$(printf 'n\377me'); do
    XDG_CONFIG_HOME=$home timeout -s KILL 5 env -u DISPLAY -u LD_LIBRARY_PATH $S/proj/sparrow 2>$P/err; echo "no folder: code $?, $(grep -c 'cannot use the folder' $P/err) message"
done; cd $S; rm -rf relative

start $H/bighash; wait_for big 3; key ctrl+l; pause 0.5; key ctrl+c; pause 1; n=$(timeout 5 xclip -o -selection clipboard | wc -c)
t=$(date +%s%N); key ctrl+t; for i in $(seq 200); do case "$(title)" in 'New tab'*|Start*) break;; esac; pause 0.1; done; echo "long address: copied $n characters, a new tab after $(( ($(date +%s%N) - t) / 1000000 )) ms"; stop

cat > $P/hang.sh <<'I'
unset SPARROW_NEW_INSTANCE; export SPARROW_ANSWER_WAIT=3; B="env -u LD_LIBRARY_PATH $1/proj/sparrow"
$B $2/second & one=$!; sleep 5; kill -STOP $one
$B $2/long & two=$!; sleep 5; echo "second start while the first hangs: $(xdotool search --onlyvisible --name '^Sparrow$' | wc -l) window with a message"
python3 -I $1/shot.py $1/s19-hang.png; xdotool search --onlyvisible --name '^Sparrow$' windowfocus; xdotool key alt+e
for i in $(seq 30); do kill -0 $one 2>/dev/null || break; sleep 0.5; done; sleep 5
echo "ended and started again: first $(kill -0 $one 2>/dev/null && echo runs || echo gone), second $(kill -0 $two 2>/dev/null && echo runs || echo gone), $(xdotool search --onlyvisible --name ' - Sparrow$' | wc -l) window"
kill $two; wait $two
I
timeout 60 dbus-run-session -- bash $P/hang.sh $S $H 2>>$S/app.log | grep '^second\|^ended'
