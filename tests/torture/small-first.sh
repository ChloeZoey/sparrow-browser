# On the small computer: the very first start, when the block lists are prepared. That takes far
# more memory than browsing. Does it finish, how low does the memory get, can one browse after it?
rm -rf /home/u; mkdir -p /home/u; chown 1000:1000 /home/u; SKIP=${SKIP-1}
echo "system alone: $(state)"; a=$(now); low=9999; most=0; o=; q=0; n=0
sparrow sparrow:start; echo "window after $(wait_title '*Sparrow' 200) s"
while [ $(( $(now) - a )) -lt ${PREP:-900} ] && [ $q -lt 8 ]; do
    sleep 3; v=$(mi MemAvailable); [ $v -lt $low ] && low=$v; v=$(( $(mi SwapTotal) - $(mi SwapFree) )); [ $v -gt $most ] && most=$v
    s=$(du -s /home/u/.cache/sparrow/filters 2>/dev/null | cut -f1); [ "$s" = "$o" ] && ! pgrep -f 'compile|make-filters' >/dev/null && q=$((q + 1)) || q=0; o=$s
    n=$((n + 1)); [ $((n % 40)) = 5 ] && shot prep-$n; alive || break
done
echo "preparing took about $(( $(now) - a )) s, ${o:-0} KB of rules in $(ls /home/u/.cache/sparrow/filters 2>/dev/null | wc -l) files | lowest free memory $low MB, most swap $most MB | browser alive: $(alive && echo yes || echo NO)"
wait_title 'Start*' 90 >/dev/null; shot after; state; echo "title: $(title)"
dmesg 2>/dev/null | grep -i 'killed process' | cut -c1-150; grep -v 'dbus\|a11y\|AT-SPI\|^$' /share/log | sort | uniq -c | sort -rn | head -6 | cut -c1-200
pkill -TERM -x sparrow; sleep 5
