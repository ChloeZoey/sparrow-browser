. $1/lib.sh; profile win17
# Windows open in the middle of the browser's and fit the screen, also with large text; a bookmark
# file gives back web addresses and local files, and nothing else.
rm -rf $P/config/sparrow/*; mkdir -p $P/config/gtk-3.0
box() { eval $(xdotool getwindowgeometry --shell $1); }
where() { local w=$(xdotool search --name "$2" | tail -1); [ -z "$w" ] && { echo "$1: not open"; return; }
  box $MAIN; local mx=$((X + WIDTH/2)) my=$((Y + HEIGHT/2)) sh=$(xdotool getdisplaygeometry | cut -d' ' -f2); box $w
  local dx=$((X + WIDTH/2 - mx)) dy=$((Y + HEIGHT/2 - my))
  echo "$1: $([ ${dx#-} -le 12 ] && [ ${dy#-} -le 12 ] && echo in the middle || echo "off by $dx $dy"), $([ $((Y + HEIGHT)) -le $sh ] && echo on the screen || echo "ends at $((Y + HEIGHT)) of $sh")"; }
for font in 10 17; do
  printf '[Settings]\ngtk-font-name=Sans %s\n' $font > $P/config/gtk-3.0/settings.ini
  start $H/long; for i in $(seq 40); do case "$(title)" in long*) break;; esac; pause 0.5; done; pause 1
  MAIN=$(xdotool search --name ' - Sparrow$' | head -1)
  key shift+Escape; pause 2; where "text $font, status" '^How Sparrow is running$'; xdotool key Escape; pause 1
  key ctrl+j; pause 1.5; where "text $font, downloads" '^Downloads$'; xdotool key Escape; pause 1
  key ctrl+shift+o; pause 1.5; where "text $font, bookmarks" '^Bookmarks$'
  if [ $font = 10 ]; then
    cat > $P/in.html <<'H'
<!DOCTYPE NETSCAPE-Bookmark-file-1><DL><p><DT><A HREF="file:///usr/share/doc/">Local</A>
<DT><A HREF="javascript:alert(1)">Script</A><DT><A HREF="https://example.org/">Web</A></DL>
H
    box $(xdotool search --name '^Bookmarks$' | tail -1); python3 -I $S/shot.py $S/s17-bookmarks.png
    xdotool mousemove $((X + 45)) $((Y + HEIGHT - 24)) click 1; pause 2; xdotool type "$P/in.html"; pause 1; xdotool key Return; pause 2
    python3 -I $S/shot.py $S/s17-import.png; echo "imported: $(grep -rhoE '(file|https?|javascript):[^"	 ]*' $P/config/sparrow/bookmarks* $P/data/sparrow/bookmarks* 2>/dev/null | sort -u | tr '\n' ' ')"
  fi
  xdotool key Escape; pause 1; stop
done
