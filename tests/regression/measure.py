#!/usr/bin/env python3
"""usage: measure.py PID  -> PSS/USS of PID and all descendants"""
import os, sys
kids = {}
for p in os.listdir('/proc'):
    if p.isdigit():
        try: s = open(f'/proc/{p}/stat').read()
        except OSError: continue
        kids.setdefault(int(s.rsplit(')',1)[1].split()[1]), []).append(int(p))
todo, tot, rows = [int(sys.argv[1])], [0,0,0], []
while todo:
    p = todo.pop(); todo += kids.get(p, [])
    try:
        r = dict(l.split()[:2] for l in open(f'/proc/{p}/smaps_rollup') if l[0].isupper())
        name = open(f'/proc/{p}/comm').read().strip()
    except (OSError, ValueError): continue
    pss, priv, swap = int(r['Pss:']), int(r['Private_Clean:'])+int(r['Private_Dirty:']), int(r['SwapPss:'])
    tot[0]+=pss; tot[1]+=priv; tot[2]+=swap; rows.append((name,pss//1024,priv//1024))
for n in rows: print('   %-18s PSS %4d MB  private %4d MB' % n)
print('TOTAL PSS %d MB  private %d MB  swap %d MB' % tuple(x//1024 for x in tot))
