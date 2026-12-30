#!/bin/bash
# Memory that Sparrow itself never gives back: the same round of windows, tabs and menus 1 and 5 times, each
# run ended normally; prints the leaks by the Sparrow function that asked for them, with both counts.
. "$(dirname "$0")/monkey-aim.sh"
export LEAKS=1 AIM_ASAN=fast_unwind_on_malloc=0:malloc_context_size=40      # whole stacks, slower
round() { aim leaks$1 '
page() { key ctrl+l; sleep .2; type "http://127.0.0.1:8000/$1"; key Return; sleep 1; idle >/dev/null; }
fresh http://127.0.0.1:8000/long
for i in $(seq '$1'); do
    key ctrl+t; sleep .4; page form; key ctrl+f; type spar; key Return Escape; sleep .2; key ctrl+w; sleep .3
    key ctrl+shift+p; sleep .4; page down; click 65 126; sleep .8; key Return; sleep .8; key Escape; key ctrl+w; sleep .5
    settings $((i % 11 + 1)); type font; sleep .4; key Escape Escape; sleep .3; key Escape
    key ctrl+shift+o; sleep .6; type lon; sleep .3; key Escape; sleep .2; key Escape
    key ctrl+j; sleep .5; key Escape; key shift+Escape; sleep 2.5; key Escape
    click 172 38; sleep .6; key Escape; key ctrl+d; sleep .5; key Escape
    click 100 70 3; sleep .4; key Escape; click 500 400 3; sleep .4; key Escape; key ctrl+shift+t; sleep .6; key ctrl+w; sleep .3
done
shot end; kill -TERM $SPARROW; wait $SPARROW; echo "ended with $?"' | grep ended; }
for n in ${ROUNDS:-1 5}; do round $n; done
python3 -I - $TT/runs/monkey-leaks1 $TT/runs/monkey-leaks5 <<'X'
import sys, re, glob, collections
def read(d):
    got = collections.Counter(); size = collections.Counter(); total = 0
    for f in glob.glob(d + '/asan*'):
        for part in re.split(r'\n\n', open(f, errors='replace').read()):
            m = re.search(r'(Direct|Indirect) leak of (\d+) byte\(s\) in (\d+) object', part)
            if not m: continue
            total += int(m[2])
            own = re.findall(r'in (\S+) /\S*sparrow/(\S+?):(\d+)', part)
            own = [o for o in own if o[0] != 'main']
            if own:
                k = m[1] + ' ' + ' < '.join('%s %s:%s' % o for o in own[:3])
                got[k] += int(m[3]); size[k] += int(m[2])
    return got, size, total
a, b = read(sys.argv[1]), read(sys.argv[2])
print('all leaks: %d bytes after 1 round, %d after 5' % (a[2], b[2]))
for k in sorted(b[0], key=lambda k: a[0][k] - b[0][k]):
    print('%4d -> %4d objects, %6d -> %6d bytes  %s' % (a[0][k], b[0][k], a[1][k], b[1][k], k))
X
