. $1/lib.sh
profile t1; rm -rf $P/data $P/config/sparrow/sites.ini
start $H/ad; pause 30; echo "blocker on : $(title)"; stop
printf '[127.0.0.1]\nadblock=false\njavascript=true\n' > $P/config/sparrow/sites.ini
rm $P/data/sparrow/session; start $H/ad; pause 10; echo "blocker off: $(title)"; stop
rm $P/config/sparrow/sites.ini $P/data/sparrow/session
start $H/setcookie; pause 5; echo "$(title)"; stop; rm $P/data/sparrow/session
start $H/readcookie; pause 5; echo "after restart: $(title)"; stop; rm $P/data/sparrow/session
start $H/js; pause 5; echo "js default: $(title)"; stop; rm $P/data/sparrow/session
printf '[127.0.0.1]\njavascript=false\n' > $P/config/sparrow/sites.ini
start $H/js; pause 5; echo "js disabled: $(title)"; stop; rm $P/data/sparrow/session $P/config/sparrow/sites.ini
rm -f $P/dl/*; start $H/dl; pause 6; key Return; pause 3; echo "download dir: $(ls $P/dl)"; stop; rm $P/data/sparrow/session
start https://expired.badssl.com/; pause 8; echo "expired cert title: $(title)"; python3 -I $S/shot.py $S/tls.png; stop; rm $P/data/sparrow/session
