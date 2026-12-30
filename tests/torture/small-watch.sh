# On the small computer: a page that is too heavy for it. Every 5 seconds: free memory, how much all
# programs wait for memory (pressure); at the end, or once Sparrow has paused the page, how soon a new tab answers. WATCH=address, FOR=seconds
[ -n "$ARGS" ] && printf "$ARGS" >> /home/u/.config/sparrow/config.ini
sparrow sparrow:start; wait_title 'Start*' 200 >/dev/null; settled 60 >/dev/null; echo "start: $(state)"
x search --onlyvisible --name 'Sparrow$' windowactivate --sync; x key --clearmodifiers ctrl+l; sleep 1; x type --delay 40 "${WATCH:-https://www.theguardian.com/international}"; x key Return; a=$(now); k=0
while [ $(( $(now) - a )) -lt ${FOR:-420} ]; do
    sleep 5; grep -q 'paused a page' /share/log && echo "paused after $(( $(now) - a )) s" && break
    case "$(title)" in "Can't open"*) shot failed; echo "did not open, once more"; x key --clearmodifiers F5;; esac
    echo "$(( $(now) - a )) s: free $(mi MemAvailable) MB, swap $(( $(mi SwapTotal) - $(mi SwapFree) )) MB, $(awk '{printf "%s %s %s ", $1, $2, $3}' /proc/pressure/memory)| io $(awk '/^full/{print $2}' /proc/pressure/io) | page $(awk '/^VmRSS/{printf "%d", $2/1024}' /proc/$(pgrep WebKitWebProces | tail -1)/status 2>/dev/null) MB | killed $(kills), stopped $(grep -c 'page process stopped\|stopped a page' /share/log) | $(title | cut -c1-30)"
done
shot paused; a=$(now); x key --clearmodifiers ctrl+t; echo "new tab after $(wait_title 'New tab*' 60) s, its page after $(wait_title 'Start*' 200) s more"; shot end; tail -3 /share/log
