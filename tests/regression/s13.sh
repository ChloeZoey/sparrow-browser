. $1/lib.sh; profile sec13
# A file chosen in a form arrives whole, and what mpv is started with.
printf '[browser]\nvideo-quality=480\nboard-video-decoder=false\n' > $P/config/sparrow/config.ini
ready() { for i in $(seq 40); do case "$(title)" in "$1"*) break;; esac; pause 1; done; }
python3 -c "open('$P/dl/holiday photo.bin','wb').write(bytes(range(256))*4096)"
start $H/upform; ready upform; pause 1
xdotool mousemove 60 130 click 1; pause 3; xdotool type "$P/dl/holiday photo.bin"; pause 1; xdotool key Return; pause 4
python3 -I $S/shot.py $S/s13-up.png
echo "file sent: $(title)"
stop
mkdir -p $S/fake    # in Python: the Debian 12 folder has no shell
printf '#!/usr/bin/python3 -I\nimport sys\nopen("%s/mpv.args", "w").write("\\n".join(sys.argv[1:]) + "\\n")\n' $S > $S/fake/mpv; chmod +x $S/fake/mpv
play() { printf '[browser]\nvideo-quality=%s\nboard-video-decoder=%s\n' $2 $3 > $P/config/sparrow/config.ini
  rm -f $P/data/sparrow/session $S/mpv.args; PATH=$S/fake:$PATH start $H/one; ready "page /one"; pause 1
  xdotool mousemove 982 17 click 1; pause 1; xdotool mousemove 790 150 click 1; pause 3
  echo "mpv, $1: $(grep -E '^--(hwdec|ytdl-format|vo|vid)|^http|^--$' $S/mpv.args 2>/dev/null | cut -c1-60 | tr '\n' ' ')"; stop; }
play "480p" 480 false
play "sound only, a board's decoder" 0 true
