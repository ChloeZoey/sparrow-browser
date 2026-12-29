. $1/lib.sh; profile gate; : > $P/config/sparrow/config.ini
dl() { ls -A $P/dl 2>/dev/null | tr '\n' ' '; }
go() { rm -f $P/data/sparrow/session $P/dl/* $P/dl/.??*; start "$@"; pause 11; }
for p in autodl-blob autodl-attr autodl-one autodl-frame "exp?revoke"; do go $H2/$p; echo "$p, unanswered: [$(dl)]"; stop; done
go $H2/autodl-loop; pause 6; echo "loop unanswered: [$(dl)]"; key Escape; pause 5; echo "  after cancel: [$(dl)]"; stop
go $H2/autodl-blob; key Return; pause 3; echo "blob .desktop, Enter (default Cancel): [$(dl)]"; stop

go "$H2/exp?revoke"; xdotool mousemove 300 200 click 1; pause 3; echo "export button, unanswered: [$(dl)]"; xdotool key Return; pause 3; echo "  Download: [$(dl)] content=[$(cat $P/dl/export.csv 2>/dev/null)]"; stop
go $H/dl; python3 -I $S/shot.py $S/g-csv.png; echo "plain file unanswered: [$(dl)]"; xdotool key Return; pause 3; echo "  Download: [$(dl)]"; stop
go $H2/downloads; xdotool mousemove 300 235 click 1; pause 3; xdotool key Escape; pause 2; echo "click then cancel: [$(dl)]"; xdotool mousemove 300 235 click 1; pause 3; xdotool key Return; pause 3; echo "  click the same link again, accept: [$(dl)]"; stop
echo "--- dialogs"
go $H2/confirms; for i in $(seq 6); do xdotool key Return; pause 3; done; pause 3; echo "6 confirms 2 s apart, each answered: $(title)"; stop
go $H2/alerts; for i in 1 2 3 4; do xdotool mousemove 500 432 click 1; pause 1; done; pause 3; echo "50 alerts in a loop: $(title)"; stop
echo "CRITICAL: $(grep -c CRITICAL $S/gate.out)"
