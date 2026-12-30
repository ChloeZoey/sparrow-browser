echo "before Sparrow: $(state)"; rm -rf /home/u; mkdir -p /home/u/.config/sparrow; printf '[browser]\nlist-update=off\nrestore-session=false\n' > /home/u/.config/sparrow/config.ini; chown -R 1000:1000 /home/u
a=$(now); sparrow sparrow:about; echo "window after $(wait_title '*Sparrow' 100) s"; o=; q=0
while [ $(( $(now) - a )) -lt 700 ] && [ $q -lt 5 ]; do sleep 4; s=$(du -s /home/u/.cache/sparrow/filters 2>/dev/null | cut -f1); [ "$s" = "$o" ] && [ "${s:-0}" -gt 60000 ] && q=$((q + 1)) || q=0; o=$s; done
echo "lists ready after about $(( $(now) - a )) s: $o KB"; wait_title 'About*' 60; shot ready; state;
# a page with a video, so that the media parts are looked up once, as on a computer in use
printf '<title>media</title><video src=x.webm></video><script>document.title="media "+document.createElement("video").canPlayType("video/webm")</script>' > /home/u/m.html; chown 1000 /home/u/m.html
x key --clearmodifiers ctrl+l; sleep 2; x type --delay 60 "file:///home/u/m.html"; x key Return; echo "media: $(wait_title 'media*' 120) s"; settled 120; rm /home/u/m.html; ls -la /home/u/.cache/gstreamer-1.0 2>/dev/null | tail -1
 ls /home/u/.cache/sparrow/filters | wc -l; pkill -TERM -x sparrow; sleep 5; tail -3 /share/log
