import json, sys, statistics as st
r = json.load(open(sys.argv[1]))
sites = list(dict.fromkeys(x['site'] for x in r)); cfgs = list(dict.fromkeys(x['cfg'] for x in r))
def med(s, c, k):
    v = [x[k] for x in r if x['site'] == s and x['cfg'] == c and k in x]
    return st.median(v) if v else None
for k, label in (('fps', 'frames per second while scrolling/animating'), ('scrollcpu', 'processor seconds in the 8 s scroll'),
                 ('load', 'load time, ms'), ('cpu', 'processor seconds to load'), ('memory', 'memory, MB')):
    print('\n' + label); print('  %-16s' % '' + ''.join('%14s' % c for c in cfgs))
    for s in sites:
        print('  %-16s' % s + ''.join('%14s' % ('-' if med(s, c, k) is None else round(med(s, c, k), 1)) for c in cfgs))
print('\nfailed runs:', sum('memory' not in x for x in r), 'of', len(r))
