. $1/lib.sh; profile sec12
# Names from pages cannot disguise themselves, files and odd spellings can be typed, network
# errors are told apart by code, the number pad picks tabs, and quitting with "stop" is a
# normal exit.
printf '[browser]\nsearch-engine=custom\nsearch=http://127.0.0.1:8765/getform2?q=%%s\nhomepage=sparrow:home\nclear-cache-on-quit=true\n' > $P/config/sparrow/config.ini
ready() { for i in $(seq 40); do case "$(title)" in "$1"*) break;; esac; pause 1; done; }
type_() { key ctrl+l; pause 1; xdotool type "$1"; xdotool key Return; pause 3; echo "typed '$1' -> $(title | cut -c1-60)"; }
printf '<!doctype html><meta charset=utf-8><title>invoice \xe2\x80\xaegpj.exe</title>x' > $P/page.html
printf 'plain' > "$P/some notes.txt"
export SPARROW_DEBUG_ERRORS=1; : > $S/app.log
start $H/getform; ready "form got"
key ctrl+l; pause 1; xdotool type "$P/page.html"; xdotool key Return; ready invoice; echo "disguised title: $(title | od -An -c | tr -d ' \n' | cut -c1-40)"
key ctrl+l; pause 1; xdotool type "$P/some notes.txt"; xdotool key Return; pause 3; echo "text file: $(title | sed "s#file://.*/#file:...#")"
type_ '/no/such/file'
type_ 'Sparrow:About'
type_ 'http://127.0.0.1:8799/'
type_ 'http://sparrow-qa-nonexistent-zz.test/'
key ctrl+l; pause 1; xdotool type "file://$P/missing.html"; xdotool key Return; pause 3; echo "file that is not there: $(title | sed "s#file://.*/#file:...#")"
python3 -I $S/shot.py $S/s12-file.png
grep -o 'load error [0-9]*: [a-zA-Z-]* [0-9]*' $S/app.log | sort | uniq -c
key ctrl+t; pause 2; type_ 'and/or'; key ctrl+t; pause 2
key ctrl+KP_1; pause 1; echo "number pad 1: $(title)"
key ctrl+KP_2; pause 1; echo "number pad 2: $(title)"
stop
rm -f $P/data/sparrow/session; start $H2/downloads; ready Downloads; pause 6
xdotool mousemove 300 335 click 1; pause 3; xdotool key Return; pause 2
key ctrl+q; pause 2; python3 -I $S/shot.py $S/s12-quit.png; xdotool key alt+q
for i in 1 2 3 4 5 6 7 8; do kill -0 $PID 2>/dev/null || break; pause 1; done
echo "quit and stop: alive=$(kill -0 $PID 2>/dev/null && echo yes || echo no) | page cache left: $(ls -d $XDG_CACHE_HOME/sparrow/WebKitCache 2>/dev/null | wc -l)"
stop
