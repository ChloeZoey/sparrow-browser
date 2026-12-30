. $1/lib.sh; profile traps20
# What a page may do with one click or none: programs, windows, downloads and printing.
D=$P/data/sparrow; rm -rf $D; printf '[browser]\nrestore-session=true\n' > $P/config/sparrow/config.ini
wait_for() { for i in $(seq 200); do case "$(title)" in "$1"*) break;; esac; pause 0.3; done; pause ${2:-1}; }
all() { xdotool search --onlyvisible --class sparrow 2>/dev/null; }
windows() { echo $(( $(all | wc -l) - 1 )); }          # besides the browser's own
press() { xdotool mousemove 400 400 click 1; pause ${1:-2}; }
mkdir -p $P/data/applications $P/bin; printf '#!/bin/sh\necho x >> %s/mails\n' $P > $P/bin/mailer; chmod +x $P/bin/mailer
printf '[Desktop Entry]\nType=Application\nName=Mailer\nExec=%s/bin/mailer %%u\nMimeType=x-scheme-handler/mailto;\n' $P > $P/data/applications/mailer.desktop
printf '[Default Applications]\nx-scheme-handler/mailto=mailer.desktop\n' > $P/config/mimeapps.list
mkdir -p $D; printf 'javascript:void(document.title="RAN")\tScript\t1\t1\nhttp://127.0.0.1:8765/one\tPage\t1\t1\n' > $D/bookmarks
start sparrow:home; wait_for Start 2; python3 -I $S/shot.py $S/s20-home.png; xdotool mousemove 272 335 click 1; pause 2; echo "a script among the favorites: $(title)"; stop; rm -rf $D
start "$H/trap?mails"; wait_for trap 1; press 3; echo "mail programs for one click: $(cat $P/mails 2>/dev/null | wc -l)"
key ctrl+l; xdotool type "$H/trap?links"; key Return; pause 3; press 3; echo "tabs for one click on 20 links: $(( $(grep -c . $D/session) - 2 ))"; stop; rm -rf $D
start "$H/trap?app"; wait_for trap 1; press 2; echo "after a link for another program: $(title)"; python3 -I $S/shot.py $S/s20-app.png
key ctrl+l; xdotool type "$H/trap?later"; key Return; pause 1.5; key ctrl+t; pause 5; echo "a download from a tab behind asks at once: $(windows)"
key ctrl+Page_Up; pause 2; echo "... and when its tab is shown: $(windows)"; python3 -I $S/shot.py $S/s20-later.png
all | tail -1 | xargs -r xdotool windowfocus; xdotool key Escape; pause 1; echo "after Cancel: $(windows)"
key ctrl+l; xdotool type "$H/trap?print"; key Return; pause 4; echo "a page that prints on a timer: $(windows) window"
xdotool mousemove 672 568 click 1; pause 2; echo "... after closing it: $(windows)"
stop; echo "ended with a print window on its way: $(kill -0 $PID 2>/dev/null && echo no || echo yes)"
