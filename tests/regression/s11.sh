. $1/lib.sh; profile sec11
# Forms keep what was typed, typed addresses are not sent to the search engine, a download
# that is cut short does not count as saved, and damaged settings are not thrown away.
printf '[browser]\nsearch-engine=custom\nsearch=http://127.0.0.1:8765/getform2?q=%%s\nthis line is damaged\nhomepage=sparrow:home\n' > $P/config/sparrow/config.ini
ready() { for i in $(seq 40); do case "$(title)" in "$1"*) break;; esac; pause 1; done; }
type_() { key ctrl+l; pause 1; xdotool type "$1"; xdotool key Return; pause 3; echo "typed '$1' -> $(title | cut -c1-60)"; }
start $H/getform; ready "form got"; echo "GET form: $(title)"
type_ '127.0.0.1:8765/getform2?a b'
type_ 'http://127.0.0.1:8765/getform2?c d'
type_ 'u:secret@127.0.0.1:8765/getform2?login'
type_ 'LOCALHOST:8765/getform2?caps'
type_ '12:30'
type_ 'and/or'
type_ 'two words'
key ctrl+l; pause 1; xdotool type 'http://127.0.0.1:8765/cutdl'; xdotool key Return; pause 3; python3 -I $S/shot.py $S/s11-ask.png; xdotool key Return; pause 4; python3 -I $S/shot.py $S/s11-cut.png
stop
echo "settings after the damaged line kept: $(grep -c '^search=' $P/config/sparrow/config.ini) | copy: $(ls $P/config/sparrow | grep -c damaged)"
