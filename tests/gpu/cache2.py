import os, subprocess, shutil, sys, re, glob
S = sys.argv[1]; P = os.environ['SPARROW_PROJ']
prof = S + '/cprof'
def run(label, cfg, env_extra, keep=False, phases='again', url='file://%s/blocks.html' % S):
    if not keep: shutil.rmtree(prof, ignore_errors=True)
    for d in ('config/sparrow', 'data', 'cache'): os.makedirs('%s/%s' % (prof, d), exist_ok=True)
    open(prof + '/config/sparrow/config.ini', 'w').write('[browser]\nrestore-session=false\nlist-update=off\nwarm-start=false\n' + cfg)
    env = dict(os.environ, XDG_CONFIG_HOME=prof + '/config', XDG_DATA_HOME=prof + '/data', XDG_CACHE_HOME=prof + '/cache',
               SPARROW_FILTERS=P + '/filters', SPARROW_FILTER_STORE=S + '/store', SPARROW_SKIP_SETUP='1',
               SPARROW_NEW_INSTANCE='1', SPARROW_BENCH_URL=url, SPARROW_BENCH_PHASES=phases, **env_extra)
    r = subprocess.run([P + '/sparrow', url], env=env, capture_output=True, text=True, timeout=150)
    m = re.search(r'BENCH .*', r.stdout)
    got = dict(re.findall(r'(load2?|newtab)=(\d+)', m[0] if m else ''))
    shader = sum(os.path.getsize(f) for f in glob.glob(prof + '/cache/mesa_shader_cache*/**', recursive=True) if os.path.isfile(f))
    print(f"{label:44s} first page {got.get('load','?'):>6s} ms   second visit {got.get("load2","?"):>5s} ms   new tab {got.get("newtab","?"):>5s} ms", flush=True)
shm = {'WEBKIT_DMABUF_RENDERER_FORCE_SHM': '1'}
for i in range(1, 6):
    run(f'default #{i}', '', {}, phases='again,tab')
    run(f'GPU, empty cache #{i}', 'gpu=true\n', shm, phases='again,tab')
    run(f'GPU, same cache again #{i}', 'gpu=true\n', shm, keep=True, phases='again,tab')
