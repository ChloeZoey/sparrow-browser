. $1/lib.sh; profile sec5; : > $P/config/sparrow/config.ini; : > $P/config/sparrow/sites.ini; mkdir -p $P/data/sparrow/security $P/dl
printf 'https://secret-bank.test/account\tMy secret bank\n' > $P/data/sparrow/bookmarks
{ echo localhost; echo evil.test; seq -f 'x%g.invalid' 200; } | sort > $P/data/sparrow/security/phishing.hosts
go() { rm -f $P/data/sparrow/session; start "$@"; pause 8; }
dl() { ls $P/dl | tr '\n' ' '; }
bad() { tail -n +$((N+1)) $S/server2.log | grep -c 'GET /small'; }
echo "### bookmarks"
go $H2/schemes; pause 2; echo "   $(title | cut -c1-100)"; xdotool mousemove 300 300 click 1; pause 3; echo "   link from a web page to sparrow:home -> $(tail -1 $P/data/sparrow/session) | $(title | cut -c1-30)"; stop
go sparrow:home; echo "   typed/own start page still works: $(title)"; xdotool mousemove 600 600; python3 -I $S/shot.py $S/sec-home.png; stop
echo "### danger list"
for u in 'http://localhost.:8770/small' 'http://sub.localhost:8770/small' 'http://a.b.localhost.:8770/small'; do N=$(wc -l < $S/server2.log); go "$u"; echo "   $u -> $(title | cut -c1-28) | server hit: $(bad)"; stop; done
go http://localhost.:8770/small; xdotool mousemove 478 458 click 1; pause 4; echo "   'open anyway' on the dotted name -> $(title)"; stop
N=$(wc -l < $S/server2.log); go $H2/blank-link; xdotool mousemove 300 150 click 1; pause 4; echo "   new-tab link: tabs [$(tail -n +2 $P/data/sparrow/session | tr '\n' ' ')] hit: $(bad) | $(title | cut -c1-30)"; stop
echo "### downloads"
go $H2/autodl-frame; echo "   cross-site frame: saved [$(dl)]"; stop
go $H2/autodl-loop; pause 6; python3 -I $S/shot.py $S/sec-ask.png; echo "   loop of 12, nobody answers: saved [$(dl)]"; key Escape; pause 5; echo "   after pressing Escape (cancel): saved [$(dl)]"; stop
go $H2/autodl-one; key Return; pause 3; echo "   run.sh, Enter pressed (default is Cancel): saved [$(dl)]"; stop
go $H/dl; key Return; pause 3; echo "   ordinary file, Enter pressed (default is Download): saved [$(dl)]"; stop; rm -f $P/dl/*
echo "### blocked count"
printf '[browser]\nshield-count=true\n' > $P/config/sparrow/config.ini; go $H2/spam-console; pause 10; xdotool mousemove 942 17; pause 2; python3 -I $S/shot.py $S/sec-spam.png; echo "   $(title)"; stop
go $H/ad; xdotool mousemove 600 600; xdotool mousemove 942 17; pause 2; python3 -I $S/shot.py $S/sec-count.png; stop; : > $P/config/sparrow/config.ini
echo "### user@host, perms"
chmod 775 $P/config/sparrow; go "http://paypal.com@127.0.0.1:8765/two"; python3 -I $S/shot.py $S/sec-user.png; echo "   config folder mode now: $(stat -c %a $P/config/sparrow)"; stop
