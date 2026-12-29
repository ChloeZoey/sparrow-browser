#!/usr/bin/env python3
"""perf-sample.py PID -> JSON: processor ticks used so far by PID and its descendants
(their own and their reaped children's), PSS in MB in all and per kind of process."""
import os, sys, json
kids = {}
for p in os.listdir('/proc'):
    if p.isdigit():
        try: s = open(f'/proc/{p}/stat').read()
        except OSError: continue
        kids.setdefault(int(s.rsplit(')', 1)[1].split()[1]), []).append(int(p))
todo, ticks, pss, kinds = [int(sys.argv[1])], 0, 0, {}
while todo:
    p = todo.pop(); todo += kids.get(p, [])
    try:
        f = open(f'/proc/{p}/stat').read().rsplit(')', 1)[1].split()
        name = open(f'/proc/{p}/comm').read().strip()
        r = dict(l.split()[:2] for l in open(f'/proc/{p}/smaps_rollup') if l[0].isupper())
    except (OSError, ValueError): continue
    ticks += sum(int(x) for x in f[11:15])           # utime stime cutime cstime
    mb = int(r['Pss:']) / 1024
    pss += mb
    if name in ('bwrap', 'xdg-dbus-proxy'): name = 'sandbox'
    kinds[name] = kinds.get(name, 0) + mb
print(json.dumps({'ticks': ticks, 'pss': round(pss, 1), 'kinds': {k: round(v, 1) for k, v in kinds.items()}}))
