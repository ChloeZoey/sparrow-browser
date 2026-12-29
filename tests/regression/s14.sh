. $1/lib.sh; profile sec14; export XDG_CACHE_HOME=$P/cache
# Preparing the block lists: closing Sparrow meanwhile does not lose the parts that are done, and
# a part cut short (power gone while it was written) is made again.
F=$XDG_CACHE_HOME/sparrow/filters; all=$(ls $S/proj/filters/ads-*.json | wc -l)
parts() { ls $F 2>/dev/null | grep -c 'ContentRuleList-ads'; }
when() { stat -c %Y $F/ContentRuleList-ads-0* 2>/dev/null; }
wait_for() { for i in $(seq 120); do [ "$(parts)" -ge $1 ] && break; pause 0.5; done; }
start $H/one; wait_for $(( (all+1)/2 )); first=$(when); stop; pause 2
[ "$(parts)" -lt $all ] && echo "closed before the end: yes" || echo "closed before the end: no ($(parts) of $all)"
start $H/one; wait_for $all; for i in $(seq 40); do case "$(title)" in "page /one"*) break;; esac; pause 1; done
echo "all parts: $([ "$(parts)" = $all ] && echo yes) | first part kept: $([ "$first" = "$(when)" ] && echo yes || echo no) | $(title)"; stop
f=$(ls $F/ContentRuleList-ads-0*); truncate -s 1000 "$f"; touch -d 2020-01-01 "$f"; old=$(when); pause 1
start $H/one; for i in $(seq 40); do case "$(title)" in "page /one"*) break;; esac; pause 1; done
echo "damaged part made again: $([ "$old" != "$(when)" ] && echo yes || echo no) | its size: $([ $(stat -c %s $F/ContentRuleList-ads-0*) -gt 1000 ] && echo whole || echo still short) | parts: $([ "$(parts)" = $all ] && echo all) | $(title)"; stop
