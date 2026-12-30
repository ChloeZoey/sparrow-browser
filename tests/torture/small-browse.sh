# On the small computer: pages from light to heavy in one tab. For each: seconds until its title
# is there and until it is quiet, whether it was killed, how long a new tab takes to answer, memory.
stopped() { grep -c 'page process stopped' /share/log; }
echo "system alone: $(state)"
[ -n "$ARGS" ] && printf "$ARGS" >> /home/u/.config/sparrow/config.ini      # more settings for this run
a=$(now); sparrow sparrow:start; echo "window after $(wait_title '*Sparrow' 200) s, start page after $(wait_title 'Start*' 200) s, quiet after $(settled 100) s | $(state)"; shot 0-start
page() {
    local n=$1 url=$2 want=$3 k0=$(kills) s0=$(stopped) f0=$(faults) t q u r=ok
    x search --onlyvisible --name 'Sparrow$' windowactivate --sync; x key --clearmodifiers ctrl+l; sleep 2; x key --clearmodifiers ctrl+a; x type --delay 60 "$url"; sleep 1; x key Return
    t=$(wait_title "$want" ${MAXWAIT:-240}) || r="no title"; q=$(settled ${MAXQUIET:-150}); shot $n
    [ $(stopped) -gt $s0 ] && r="PAGE STOPPED"; alive || { wait $SPARROW; echo "$n: BROWSER ENDED, code $? | $(state)"; return 1; }
    x key --clearmodifiers ctrl+t; if u=$(wait_title '[NS][et][wa]*' 60); then x key --clearmodifiers ctrl+w; else r="$r, NO NEW TAB"; fi; sleep 3
    echo "$n: $r | title after $t s, quiet after $q s more, new tab answers after $u s | from disk: $(( $(faults) - f0 )), killed: $(( $(kills) - k0 )) | $(state) | $(title | cut -c1-40)"
}
for p in ${PAGES:-light wiki news heavy video}; do case $p in
    light) page 1-light "https://text.npr.org/" "NPR*";;
    wiki) page 2-wikipedia "https://en.wikipedia.org/wiki/House_sparrow" "House sparrow*";;
    news) page 3-guardian "https://www.theguardian.com/international" "*uardian*";;
    heavy) page 4-bbc "https://www.bbc.com/news" "BBC*";;
    video) page 5-youtube "https://www.youtube.com/results?search_query=sparrow" "*YouTube*";;
esac || break; done
pkill -TERM -x sparrow; sleep 4; echo "ended by itself after closing: $(alive && echo no || echo yes)"; grep -v 'dbus\|a11y\|^$' /share/log | sort | uniq -c | sort -rn | head -6 | cut -c1-160
