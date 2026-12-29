import http.server, time

PAGES = {
    '/alerts': "<title>alerts</title><body><h1>alert loop</h1><script>setTimeout(()=>{for(let i=0;i<50;i++)alert('again '+i);document.title='alerts done'},500)</script>",
    '/popups': "<title>popups</title><body style=margin:0><button style='width:600px;height:300px' onclick=\"for(let i=0;i<15;i++)window.open('/small?'+i,'_blank','width=200,height=100')\">open many</button><script>for(let i=0;i<10;i++)window.open('/small?auto'+i)</script>",
    '/small': "<title>small</title>popup",
    '/hang': "<title>hang</title><body><h1>about to hang</h1><script>setTimeout(()=>{while(true){}},1500)</script>",
    '/huge': "<title>huge</title><body><script>let h='';for(let i=0;i<60000;i++)h+='<p>row '+i+' lorem ipsum dolor sit amet</p>';document.body.innerHTML=h;document.title='huge done'</script>",
    '/memhog': "<title>memhog</title><body><script>const a=[];setInterval(()=>{a.push(new Array(4e6).fill(Math.random()));document.title='memhog '+a.length},150)</script>",
    '/unload': "<title>unload</title><body style=margin:0><input id=i style='width:500px;height:40px'><script>addEventListener('beforeunload',e=>{e.preventDefault();e.returnValue=''})</script>",
    '/form': "<title>form</title><body style=margin:0><form method=post action=/posted><input name=q id=q style='width:500px;height:40px'><button style='width:100px;height:40px'>send</button></form>",
    '/longtitle': "<title>" + "very long title " * 400 + "</title>x",
    '/unicode': "<meta charset=utf-8><title>Ünïcode — 日本語 עברית 🐦 &lt;b&gt;</title><body>x",
    '/notitle': "<body>no title at all",
    '/perm': "<title>perm</title><script>navigator.geolocation.getCurrentPosition(()=>document.title='geo granted',e=>document.title='geo denied');</script>",
    '/mailto': "<title>mailto</title><body style=margin:0><a href='mailto:a@b.test' style='display:block;height:200px'>mail</a><script>location='mailto:auto@b.test'</script>",
    '/downloads': "<title>downloads</title><body style=margin:0><a href=/dl-long style='display:block;height:100px;background:#ccc'>long</a><a href=/dl-dots style='display:block;height:100px;background:#aaa'>dots</a><a href=/dl-big style='display:block;height:100px;background:#888'>big slow</a><a href=/dl-stream style='display:block;height:100px;background:#666'>stream</a><a href=/evil.desktop style='display:block;height:100px;background:#444'>desktop</a>",
    '/closer': "<title>closer</title><script>setTimeout(()=>window.close(),1000)</script>I try to close myself",
    '/js-nav': "<title>jsnav</title><script>setTimeout(()=>location='/small?navigated',800)</script>",
    '/history': "<title>spa</title><body><script>setTimeout(()=>{history.pushState({},'', '/history/page2');document.title='spa page2'},800)</script>",
}

SEC = {
    # popup protection: report what the popup could load
    '/popopen': "<title>popopen</title><body style=margin:0><button style='width:700px;height:300px' onclick=\"window.open('/popad','w','width=500,height=400')\">open</button>",
    '/popad': "<title>wait</title><script>const u=['/adanalytics.js','/banners/adv/x.js','/app/main.js'];const r=[];u.forEach((s,i)=>{const e=document.createElement('script');const d=x=>{r[i]=x;if(r.filter(Boolean).length==3)document.title='POPUP '+r.join(',')};e.onload=()=>d('LOADED');e.onerror=()=>d('blocked');e.src=s;document.documentElement.appendChild(e)})</script>",
    '/autodl-frame': "<title>autodl-frame</title><iframe src='http://localhost:8770/evil.desktop'></iframe>",
    '/autodl-loop': "<title>autodl-loop</title><script>let i=0;const t=setInterval(()=>{if(++i>12)clearInterval(t);else location='/file'+i+'.bin'},300)</script>",
    '/autodl-one': "<title>autodl-one</title><script>setTimeout(()=>location='/run.sh',600)</script>",
    '/spam-console': "<title>spam</title><script>setTimeout(()=>{for(let i=0;i<100000;i++)console.log('Content blocker prevented frame displaying x from loading a resource from y');document.title='spam done'},500)</script>",
    '/schemes': "<title>schemes</title><iframe id=f src='sparrow:home'></iframe><a id=a href='sparrow:home' style='display:block;height:100px;background:#ccc'>bookmarks</a><script>let r=[];fetch('sparrow:home').then(x=>x.text()).then(t=>r.push('fetch-read:'+t.length)).catch(e=>r.push('fetch-refused'));const x=new XMLHttpRequest();try{x.open('GET','sparrow:home',false);x.send();r.push('xhr-read:'+x.responseText.length)}catch(e){r.push('xhr-refused')}setTimeout(()=>{let d='none';try{d=document.getElementById('f').contentDocument?document.getElementById('f').contentDocument.body.innerText.length:'cross-origin'}catch(e){d='refused'}document.title='SCHEMES '+r.join(' ')+' frame:'+d},1500)</script>",
    '/fullscreen': "<title>fs</title><body style=margin:0><button style='width:700px;height:300px' onclick=\"document.documentElement.requestFullscreen().then(()=>document.title='went fullscreen').catch(e=>document.title='fs refused')\">go</button>",
    '/pw-image': "<title>pwimg</title><h1>page</h1><img src='http://localhost:8770/auth'>",
    '/externals': "<title>externals</title><script>const l=['apt:nano','ssh://example.test','steam://run/1','file:///etc/passwd','magnet:?xt=urn:x'];let i=0;setInterval(()=>{if(i<l.length){const f=document.createElement('iframe');f.src=l[i];document.body&&document.body.appendChild(f);try{location=l[i]}catch(e){}i++}else document.title='externals done'},400)</script><body>x",
    '/rtc': "<title>rtc</title><script>document.title='RTCPeerConnection='+typeof RTCPeerConnection+' geo='+!!navigator.geolocation+' mediaDevices='+typeof navigator.mediaDevices</script>",
    '/spoof': "<title>My Bank</title><body><h1>spoof: this page stays</h1><script>setTimeout(()=>location='http://localhost:8770/never',800)</script>",
    '/spoof204': "<title>My Bank</title><body><h1>spoof 204</h1><script>setTimeout(()=>location='http://localhost:8770/nocontent',800)</script>",
    '/autodl-blob': "<title>blob</title><script>setTimeout(()=>{const u=URL.createObjectURL(new Blob(['#!/bin/sh\\necho pwned'],{type:'application/octet-stream'}));const a=document.createElement('a');a.href=u;a.download='blob.desktop';document.body.appendChild(a);a.click();document.title='blob clicked'},800)</script><body>x",
    '/autodl-attr': "<title>attr</title><body>x<a id=a download='attr.sh' href='data:text/plain,echo'>d</a><a id=b download='same.sh' href='/readfile'>s</a><script>setTimeout(()=>{a.click();setTimeout(()=>b.click(),300);document.title='attr clicked'},800)</script>",
    '/exp': """<title>exp</title><body style=margin:0><button id=b style='width:700px;height:300px'>export</button><script>
const q=location.search.slice(1);b.onclick=()=>{try{const u=URL.createObjectURL(new Blob(['statement'],{type:'text/csv'}));const a=document.createElement('a');a.href=u;a.download='export.csv';if(q!='detached')document.body.appendChild(a);a.click();if(q=='revoke')URL.revokeObjectURL(u);document.title='clicked '+q}catch(e){document.title='err '+e}}</script>""",
    '/blobbtn': "<title>blobbtn</title><body style=margin:0><button style='width:700px;height:300px' onclick=\"const u=URL.createObjectURL(new Blob(['statement'],{type:'text/csv'}));const a=document.createElement('a');a.href=u;a.download='export.csv';a.click();URL.revokeObjectURL(u)\">export</button>",
    '/blobkeep': "<title>blobbtn</title><body style=margin:0><button style='width:700px;height:300px' onclick=\"const u=URL.createObjectURL(new Blob(['statement'],{type:'text/csv'}));const a=document.createElement('a');a.href=u;a.download='export.csv';a.click();0\">export</button>",
    '/bloblate': "<title>blobbtn</title><body style=margin:0><button style='width:700px;height:300px' onclick=\"const u=URL.createObjectURL(new Blob(['statement'],{type:'text/csv'}));const a=document.createElement('a');a.href=u;a.download='export.csv';a.click();setTimeout(()=>URL.revokeObjectURL(u),0)\">export</button>",
    '/confirms': "<title>confirms</title><script>let n=0,r=[];const go=()=>{r.push(confirm('number '+(++n))?'y':'n');document.title='confirms '+r.join('');if(n<6)setTimeout(go,2000)};setTimeout(go,800)</script><body>x",
    '/blank-link': "<title>blanklink</title><body style=margin:0><a target=_blank href='http://localhost:8770/small' style='display:block;height:200px;background:#ccc'>listed</a>",
    '/readfile': "plain text",
}
PAGES.update(SEC)


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def head(self, code=200, ctype='text/html', extra=()):
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        for k, v in extra:
            self.send_header(k, v)
        self.end_headers()

    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0))
        data = self.rfile.read(n)
        print('POST', self.path, data[:100], flush=True)
        self.head()
        self.wfile.write(b'<title>posted</title>' + data[:200])

    def do_GET(self):
        p = self.path.split('?')[0]
        print('GET', self.path, flush=True)
        if p in PAGES:
            self.head()
            self.wfile.write(PAGES[p].encode())
        elif p in ('/evil.desktop', '/run.sh', '/invoice') or p.startswith('/file'):
            name = {'/evil.desktop': 'evil.desktop', '/run.sh': 'run.sh', '/invoice': 'invoice\u202efdp.desktop'}.get(p, p[1:])
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            from urllib.parse import quote
            self.send_header('Content-Disposition', "attachment; filename*=UTF-8''" + quote(name))
            self.end_headers()
            self.wfile.write(b'#!/bin/sh\necho pwned\n')
        elif p in ('/adanalytics.js', '/banners/adv/x.js', '/app/main.js'):
            self.head(ctype='application/javascript')
            self.wfile.write(b'1;')
        elif p == '/nocontent':
            self.send_response(204)
            self.end_headers()
        elif p == '/slow':
            self.head()
            self.wfile.write(b'<title>slow page</title><body>start ')
            self.wfile.flush()
            time.sleep(60)
        elif p == '/never':
            time.sleep(60)
        elif p == '/loop':
            self.head(302, extra=[('Location', '/loop')])
        elif p == '/e404':
            self.head(404)
            self.wfile.write(b'<title>not found here</title>404')
        elif p == '/empty':
            self.head()
        elif p == '/auth':
            self.head(401, extra=[('WWW-Authenticate', 'Basic realm="test"')])
        elif p == '/binary':
            self.head(ctype='application/octet-stream')
            self.wfile.write(b'\0\1\2' * 100)
        elif p == '/dl-long':
            self.head(ctype='text/plain', extra=[('Content-Disposition', 'attachment; filename="' + 'n' * 300 + '.txt"')])
            self.wfile.write(b'long name')
        elif p == '/dl-dots':
            self.head(ctype='text/plain', extra=[('Content-Disposition', 'attachment; filename="../../.bashrc"')])
            self.wfile.write(b'should not escape')
        elif p == '/dl-stream':
            self.head(ctype='application/zip', extra=[('Content-Disposition', 'attachment; filename="stream.zip"')])
            try:
                for _ in range(24):
                    self.wfile.write(b'y' * 40000)
                    self.wfile.flush()
                    time.sleep(0.25)
            except OSError:
                pass
        elif p == '/dl-big':
            self.head(ctype='application/zip', extra=[('Content-Disposition', 'attachment; filename="big.zip"'), ('Content-Length', str(2000000))])
            try:
                for _ in range(40):
                    self.wfile.write(b'x' * 50000)
                    self.wfile.flush()
                    time.sleep(0.25)
            except OSError:
                pass
        else:
            self.head()
            self.wfile.write(('<title>page %s</title><h1>%s</h1>' % (p, p)).encode())


http.server.ThreadingHTTPServer.daemon_threads = True
http.server.ThreadingHTTPServer(('127.0.0.1', 8770), H).serve_forever()
