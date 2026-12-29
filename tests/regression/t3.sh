. $1/lib.sh
profile t3; rm -rf $P/data; printf '[browser]\nmax-live-tabs=1\n' > $P/config/sparrow/config.ini
start $H/one $H/two $H/three; pause 30; echo "3 URLs at once: web processes=$(procs) title=$(title)"; key ctrl+Next; pause 3; echo "next: $(title) procs=$(procs)"; stop
