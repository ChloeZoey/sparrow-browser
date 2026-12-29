. $1/lib.sh; profile about
# The About page (sparrow:about): opened by typing its address from the start page and from a
# web page, and refused to a web page's own link (it shows file paths and system details).
# Run on its own: tests/run-regression.sh about (SCREEN=360x720 for the phone layout,
# DARK=1 for dark mode); look at ab-*.png.
rm -rf $P/data $P/config/sparrow/*
[ -n "$DARK" ] && printf '[browser]\ndark=true\n' > $P/config/sparrow/config.ini
printf '<title>linker</title><body style="margin:0"><a href="sparrow:about" style="display:block;font-size:60px">ABOUT LINK</a>' > $S/about-link.html
start sparrow:home; for i in $(seq 120); do case "$(title)" in Start*) break;; esac; pause 0.5; done; pause 1   # the block lists come first
typed() { key ctrl+l; xdotool type --delay 20 "$1"; xdotool key Return; pause 3; }
typed sparrow:about; echo "typed on the start page: $(title)"
python3 -I $S/shot.py $S/ab-top.png
xdotool key End; pause 1; python3 -I $S/shot.py $S/ab-end.png
typed "$H/img"; typed sparrow:about; echo "typed on a web page: $(title)"
typed "file://$S/about-link.html"; echo "page with a link: $(title)"
xdotool mousemove 120 100 click 1; pause 3; echo "after clicking its link: $(title)"
# the control: an ordinary link at the same place is followed
printf '<title>linker2</title><body style="margin:0"><a href="%s/img" style="display:block;font-size:60px">IMG LINK</a>' "$H" > $S/img-link.html
typed "file://$S/img-link.html"; xdotool mousemove 120 100 click 1; pause 3; echo "control, an ordinary link: $(title)"
# from Settings (wide screen only: the clicks are where windows.sh makes them): search
# "about", Enter on the first result, Enter on the button it lands on
if [ -z "$SCREEN" ] || [ "$SCREEN" = 1100x750 ]; then
    xdotool mousemove 981 16 click 1; pause 1; xdotool mousemove 761 327 click 1; pause 3
    SW=$(xdotool search --name '^Sparrow settings$' | head -1)
    xdotool windowfocus --sync $SW; xdotool type --delay 40 about; pause 1.5; xdotool key Return; pause 1.5
    python3 -I $S/shot.py $S/ab-settings.png; xdotool key Return; pause 3
    echo "from Settings: $(title)"
fi
echo "critical lines: $(grep -c CRITICAL $S/app.log)"
stop
