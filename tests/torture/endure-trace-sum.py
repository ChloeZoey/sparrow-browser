# What a round leaves allocated, by who asked for it: endure-trace-sum.py trace-SCENARIO ROUNDS [LINES] [PROGRAM]
import sys,os,re,collections,subprocess,bisect
t=open(sys.argv[1]).read().split('\n\n'); rounds=int(sys.argv[2]); print(t[0])
prog=sys.argv[4] if len(sys.argv)>4 else os.path.dirname(os.path.abspath(__file__))+'/../../sparrow'
sy=sorted((int(a[0],16),a[2]) for a in (l.split() for l in subprocess.run(['nm','--defined-only',prog],capture_output=True,text=True).stdout.split('\n')) if len(a)==3 and a[1] in 'tT')
keys=[s[0] for s in sy]
def name(f):
    m=re.match(r'sparrow (\S+)\+0x([0-9a-f]+)',f)
    if not m: return f
    if m[1]!='?': return m[1]
    i=bisect.bisect(keys,int(m[2],16))-1; return sy[i][1] if i>=0 else f
who=collections.Counter(); cnt=collections.Counter(); ex={}
for b in t[1:]:
    m=re.match(r'(\d+) bytes in (\d+) pieces',b)
    if not m: continue
    fr=[l.strip() for l in b.split('\n')[1:]]
    sp=[name(f) for f in fr if f.startswith('sparrow ')]
    k=' < '.join(sp[:3]) if sp else None
    if any('+0xa9d8' in f or '+0xa9d9' in f for f in fr): k='ENGINE KeyBindingTranslator text view'
    elif not k: k='(no sparrow frame) '+(next((f for f in fr if not re.match(r'(libglib|libc\.|libgobject|libstdc)',f)),'?'))
    who[k]+=int(m[1]); cnt[k]+=int(m[2]); ex.setdefault(k,b)
for k,v in who.most_common(int(sys.argv[3]) if len(sys.argv)>3 else 25): print(f'{v/rounds/1024:7.2f} KB/round {cnt[k]/rounds:7.1f} pieces  {k}')
