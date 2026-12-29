. $1/lib.sh; profile post; rm -f $P/data/sparrow/session
posts() { tail -n +$((N+1)) $S/server2.log | grep -c '^POST'; }
N=$(wc -l < $S/server2.log); start $H2/form; pause 10; xdotool mousemove 200 90 click 1; xdotool type hello; xdotool key Return; pause 4; echo "submitted: POSTs=$(posts)"
key F5; pause 3; python3 -I $S/shot.py $S/post.png; echo "F5, dialog open: POSTs=$(posts)"; key Return; pause 3; echo "  Enter (default Cancel): POSTs=$(posts) $(title)"
key F5; pause 3; xdotool mousemove 640 385 click 1; pause 3; echo "F5, 'Send again': POSTs=$(posts)"; python3 -I $S/shot.py $S/post2.png
key alt+Left; pause 4; echo "back: $(title)"; key alt+Right; pause 4; python3 -I $S/shot.py $S/post3.png; echo "forward: POSTs=$(posts) $(title)"; xdotool key Escape; pause 1
key ctrl+l; xdotool type "mailto:someone@example.test"; xdotool key Return; pause 3; python3 -I $S/shot.py $S/mail.png; echo "typed mailto: $(title)"; stop
