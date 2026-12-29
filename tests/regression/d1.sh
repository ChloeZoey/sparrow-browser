. $1/lib.sh
run() { # name url dark [sites.ini line]
  profile d1_$1_$$; printf '[browser]\ndark=%s\n' $3 > $P/config/sparrow/config.ini
  [ -n "$4" ] && printf '[127.0.0.1]\n%s\n' "$4" > $P/config/sparrow/sites.ini
  start "$2"; pause 30; echo "$1 (dark=$3 $4): $(title)"; python3 -I $S/shot.py $S/d-$1.png; stop
}
run light $H/light true
run darksite $H/darksite true
run own $H/own true
run off $H/light false
run siteoff $H/light true dark=false
run home sparrow:home true
