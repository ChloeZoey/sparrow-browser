. $1/lib.sh
profile t4; rm -rf $P/data $P/dl/*; printf '[browser]\nmax-live-tabs=1\n' > $P/config/sparrow/config.ini
start $H/links      # opens once the block lists are prepared: 10 s, or minutes on a busy computer
for i in $(seq 120); do case "$(title)" in links*) break;; esac; pause 1; done; pause 4
xdotool mousemove 100 150 click 1; pause 3; echo "target=_blank link: $(title) | web processes=$(procs) (expect 1: opener unloaded)"
key ctrl+w; pause 4; echo "back: $(title)"
xdotool mousemove 100 350 click 1; pause 5; xdotool key Return; pause 3; echo "download link: title=$(title) | files=$(ls $P/dl) | session:"; sed 's/^/    /' $P/data/sparrow/session
stop
