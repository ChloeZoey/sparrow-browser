. $1/lib.sh; profile sec10
# A page that opens a listed site must not be able to read and press the warning's "Open it anyway".
mkdir -p $P/data/sparrow/security; { echo evil.test; seq -f 'x%g.invalid' 200; } | sort > $P/data/sparrow/security/phishing.hosts; cp $P/data/sparrow/security/phishing.hosts $P/data/sparrow/security/malware.hosts
start $H/openwarn; for i in $(seq 40); do case "$(title)" in openwarn*) break;; esac; pause 1; done; pause 1; xdotool mousemove 500 400 click 1; pause 7; echo "opener reads the warning page: $(grep -o 'tried-[a-zA-Z0-9-]*' $S/server.log | tail -1) | $(title | cut -c1-45)"; stop
