import os, subprocess, shutil, sys, time, re, json
S = sys.argv[1]; P = os.environ['SPARROW_PROJ']; BIN = sys.argv[2]; out = sys.argv[3]
sites = [('scrolling page', 'file://%s/blocks.html' % S), ('animation page', 'file://%s/anim.html' % S),
         ('Wikipedia', 'https://en.wikipedia.org/wiki/Linux'), ('BBC News', 'https://www.bbc.com/news'),
         ('Guardian', 'https://www.theguardian.com/international')]
configs = {'default': ('', {}), 'gpu': ('gpu=true\n', {'WEBKIT_DMABUF_RENDERER_FORCE_SHM': '1'}),
           'gpu+threads': ('gpu=true\nthreads=true\n', {'WEBKIT_DMABUF_RENDERER_FORCE_SHM': '1'})}
if os.environ.get('NO_SHM_ENV'):                      # the program is to choose by itself
    configs = {k: (v[0], {}) for k, v in configs.items()}
def run(url, cfg, keep=False):
    prof = S + '/bprof'
    if keep: shutil.rmtree(prof + '/cache/sparrow/WebKitCache', ignore_errors=True)
    else: shutil.rmtree(prof, ignore_errors=True)
    for d in ('config/sparrow', 'data', 'cache'): os.makedirs('%s/%s' % (prof, d), exist_ok=True)
    open(prof + '/config/sparrow/config.ini', 'w').write('[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n' + configs[cfg][0])
    env = dict(os.environ, XDG_CONFIG_HOME=prof + '/config', XDG_DATA_HOME=prof + '/data', XDG_CACHE_HOME=prof + '/cache',
               SPARROW_FILTERS=P + '/filters', SPARROW_FILTER_STORE=S + '/store', SPARROW_SKIP_SETUP='1',
               SPARROW_NEW_INSTANCE='1', SPARROW_BENCH_URL=url, SPARROW_BENCH_PHASES='scroll', **configs[cfg][1])
    try: r = subprocess.run([BIN, url], env=env, capture_output=True, text=True, timeout=150)
    except subprocess.TimeoutExpired: return {}
    m = re.search(r'BENCH (.*)', r.stdout)
    return {k: float(v) for k, v in (p.split('=') for p in m[1].split() if '=' in p) if re.match(r'[\d.]+$', v)} if m else {}
names = list(configs); results = []
for turn in range(2):
    for site, url in sites:
        if url.startswith('http'): run(url, 'default')          # warm-up, thrown away
        for cfg in names[turn:] + names[:turn]:                 # each goes first once
            run(url, cfg)                                       # prepares what a second start reuses
            r = run(url, cfg, keep=True); results.append(dict(r, site=site, cfg=cfg, turn=turn))
            json.dump(results, open(out, 'w'))
            print(time.strftime('%T'), turn + 1, site, cfg, r, flush=True)
print('BENCH DONE')
