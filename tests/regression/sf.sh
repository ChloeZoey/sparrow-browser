. $1/lib.sh; profile sf
mkdir -p $P/data/sparrow/security; { echo localhost; seq -f 'x%g.invalid' 200; } > $P/data/sparrow/security/phishing.hosts
bad() { tail -n +$((N+1)) $S/server.log | grep -c '^REQ /bad'; }
go() { rm -f $P/data/sparrow/session; : > $P/config/sparrow/sites.ini; N=$(wc -l < $S/server.log); start "$1"; pause 9; }
go $H/redir; echo "redirect:  $(title | cut -c1-45) | requests reaching the site: $(bad)"; python3 -I $S/shot.py $S/sf-warn.png
xdotool mousemove 300 400 click 1; pause 0.5; stop
go http://localhost:8765/bad; echo "typed:     $(title | cut -c1-45) | reached: $(bad)"; stop
go $H/links2; xdotool mousemove 300 150 click 1; pause 4; echo "link:      $(title | cut -c1-45) | reached: $(bad)"; python3 -I $S/shot.py $S/sf-link.png; stop
go $H/framer; echo "frame:     $(title | cut -c1-45) | reached: $(bad)"; python3 -I $S/shot.py $S/sf-frame.png; stop
printf '[browser]\nblock-dangerous=false\n' > $P/config/sparrow/config.ini; go $H/redir; echo "warnings off: $(title | cut -c1-45) | reached: $(bad)"; stop; : > $P/config/sparrow/config.ini
