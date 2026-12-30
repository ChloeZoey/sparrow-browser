import http.server
import struct, zlib, sys
def png(w,h,rgb=b'\x20\x80\xd0'):
    if not rgb:                 # one bit a pixel: a gigabyte once unpacked, from a small file
        z=zlib.compressobj(9); c=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
        return b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',w,h,1,0,0,0,0))+c(b'IDAT',b''.join(z.compress(bytes(w//8+1)) for _ in range(h))+z.flush())+c(b'IEND',b'')
    c=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
    return b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+c(b'IDAT',zlib.compress((b'\0'+rgb*w)*h))+c(b'IEND',b'')
def icon(kind):               # green squares; the site's /favicon.ico is blue
    import base64
    bmp=struct.pack('<IiiHHIIiiII',40,48,48,1,24,0,0,0,0,0,0)+b'\x00\xa0\x00'*48*48
    dib=struct.pack('<IiiHHIIiiII',40,16,32,1,32,0,0,0,0,0,0)+b'\x00\xa0\x00\xff'*256+bytes(64)
    ico=lambda b,n: struct.pack('<HHH',0,1,1)+struct.pack('<BBBBHHII',n,n,0,0,1,32,len(b),22)+b
    return {'png':lambda: png(48,48,b'\x00\xa0\x00'),'ico':lambda: ico(png(48,48,b'\x00\xa0\x00'),48),'icobmp':lambda: ico(dib,16),
      'gif':lambda: b'GIF89a\x01\0\x01\0\x80\0\0\0\xa0\0\0\0\0,\0\0\0\0\x01\0\x01\0\0\x02\x02D\x01\0;','bmp':lambda: b'BM'+struct.pack('<IHHI',54+len(bmp)-40,0,0,54)+bmp,
      'jpg':lambda: base64.b64decode('''/9j/4AAQSkZJRgABAgAAAQABAAD//gAQTGF2YzYxLjE5LjEwMQD/2wBDAAgEBAQEBAUFBQUFBQYGBgYGBgYGBgYGBgYHBwcICAgHBwcGBgcHCAgICAkJCQgICAgJCQoKCgwMCwsODg4RERT/xABNAAEBAAAAAAAAAAAAAAAAAAAABgEBAQEAAAAAAAAAAAAAAAAAAAYHEAEAAAAAAAAAAAAAAAAAAAAAEQEAAAAAAAAAAAAAAAAAAAAA/8AAEQgAMAAwAwEiAAIRAAMRAP/aAAwDAQACEQMRAD8AnQESzwAAAAAAAAAAAAAAAB//2Q=='''),
      'webp':lambda: base64.b64decode('''UklGRlAAAABXRUJQVlA4IEQAAADQAwCdASowADAAPpFIn0ulpCKho4gAsBIJZwDNdoB+AAAc1HqlBAAA/urUf/8WcjEdnm//mCV+QbxEW3TIiaJR3LIAAA=='''),
      'huge':lambda: png(16000,16000,None),'hugeico':lambda: ico(png(16000,16000,None),0),'junk':lambda: b'\x89PNG\r\n\x1a\n'+b'x'*400}[kind]()
PAGE="""<title>img</title><body style=margin:0>
<img src=/i/big.png width=300 height=200><br>
<a href=/elsewhere><img src=/i/biglink.png width=300 height=150></a><br>
<nav><a href=#><img src=/i/navunsized.png></a></nav>
<img src=/i/small.png width=32 height=32>
<img src=/i/content-unsized.png>
<img src=/i/logo.svg width=200 height=200>
<img srcset="/i/set1.png 1x, /i/set2.png 2x" width=250 height=120>
<div style="width:50px;height:50px;background:url(/i/bg.png)"></div>
<script>setTimeout(()=>{const i=new Image();i.width=40;i.height=40;i.src='/i/dynamic-small.png';document.body.append(i)},1000)</script>"""
CLICKS = """<title>start</title><meta charset=utf-8><body style="margin:0;font:14px sans-serif">
<style>.b{position:absolute;width:250px;height:150px} .b img{display:block;width:250px;height:150px}</style>
<script>let n=0,what='-';const show=()=>document.title='ev='+n+' last='+what;
for(const t of ['pointerdown','mousedown','pointerup','mouseup','click','dblclick'])addEventListener(t,()=>{n++;show()},true);
function did(x){what=x;show()}</script>
<div class=b style="left:0;top:0" onmousedown="did('hijack')"><a href=/elsewhere><img src=/i/a.png width=250 height=150 alt="A red fox asleep on a mossy log in an autumn forest, with its tail over its nose &amp; &lt;one ear&gt; up"></a></div>
<div class=b style="left:270px;top:0"><img src=/i/b.png width=250 height=150><div style="position:absolute;inset:0" onclick="did('overlay')"></div></div>
<div class=b style="left:540px;top:0" onclick="did('behind')"><img src=/i/c.png width=250 height=150 style=pointer-events:none></div>
<div class=b style="left:0;top:170px"><img src=/i/d.png width=250 height=150><div style="position:absolute;left:20px;top:20px;width:210px;height:110px;background:#fff;border:1px solid" onclick="did('menu')">a menu</div></div>
<div class=b style="left:270px;top:170px"><img src=/i/e.png width=250 height=150><span style="position:absolute;left:0;top:0;width:250px;font-size:20px" onclick="did('headline')">A headline over the picture</span></div>
<div class=b style="left:540px;top:170px"><img src=/i/missing.png width=250 height=150 aria-label="A chart that is not there"></div>
<div class=b style="left:0;top:340px" oncontextmenu="event.preventDefault()"><a href=/elsewhere><img src=/i/g.png width=250 height=150 alt="Picture inside a link"></a></div>
<div class=b style="left:270px;top:340px" onclick="did('trusted='+event.isTrusted)"><img src=/i/h.png width=250 height=150></div>
<div class=b style="left:540px;top:340px" onclick="window.open('/child','w','width=400,height=300')"><img src=/i/j.png width=250 height=150></div>
<div class=b style="left:810px;top:0"><img id=slide src=/i/slide1.png style="width:180px;height:120px" width=180 height=120><button onclick="slide.src='/i/slide2.png'" style="width:180px;height:30px">next slide</button></div>
<script>addEventListener('message',()=>did('popup'))</script>"""
AD = """<title>wait</title><script>
const u={a:'/adanalytics.js',b:'/banners/adv/x.js',c:'/pagead/conversion.js',control:'/app/main.js'};
const r={};for(const[k,v]of Object.entries(u)){const s=document.createElement('script');
const done=x=>{r[k]=x;if(Object.keys(r).length==4)document.title='AD '+Object.keys(u).map(k=>k+'='+r[k]).join(' ')};
s.onload=()=>done('LOADED');s.onerror=()=>done('blocked');s.src=v;document.documentElement.appendChild(s)}</script>"""
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def send(self, body, extra=(), ctype='text/html'):
        self.send_response(200); self.send_header('Content-Type',ctype)
        for k,v in extra: self.send_header(k,v)
        self.end_headers(); self.wfile.write(body.encode())
    def do_POST(self):          # /up: says which file arrived, and how much of it
        body=self.rfile.read(int(self.headers.get('Content-Length',0)))
        head,_,rest=body.partition(b'\r\n\r\n'); data=rest.rpartition(b'\r\n--')[0]
        name=head.split(b'filename="')[-1].split(b'"')[0].decode()
        self.send('<title>uploaded %s, %d bytes, sum %d</title>'%(name,len(data),sum(data)))
    def do_GET(self):
        p=self.path
        if p=='/ad': self.send(AD)
        elif p=='/setcookie': self.send('<title>cookie set</title>',[('Set-Cookie','sess=abc; Max-Age=3600; Path=/')])
        elif p.split('?')[0]=='/stored': self.send("<title>x</title><script>if(location.search)localStorage.k=location.search.slice(1);document.title='stored='+localStorage.k</script>")
        elif p=='/pop1': self.send("<title>pop opener</title><button style='position:absolute;left:0;top:0;width:500px;height:400px' onclick=\"window.open('/pop2')\">open</button>")
        elif p=='/pop2': self.send("<title>x</title><body style=margin:0><textarea style='width:700px;height:500px' oninput=\"document.title='typed='+value\"></textarea><script>const o=opener;document.title='popup, same as its opener: agent '+(o.navigator.userAgent==navigator.userAgent)+' audio '+(typeof o.AudioContext==typeof AudioContext)+' camera '+(typeof o.navigator.mediaDevices==typeof navigator.mediaDevices)</script>")
        elif p=='/long': self.send('<title>long</title><style>p{break-after:page}</style>'+''.join('<p>Sheet %d'%i+' words to fill the line'*60 for i in range(2500)))
        elif p.startswith('/ticks'): self.send("<title>ticks</title><body style=height:600px><script>let n=0;setInterval(()=>document.title='ticks '+ ++n,500)</script>")
        elif p=='/bighash': self.send("<title>big hash</title><script>onload=()=>setTimeout(()=>{location.hash='x'.repeat(1e6)},500)</script>")
        elif p.startswith('/trap'): self.send("""<title>trap</title><body style="height:600px"><script>
const q=location.search,add=(n,u,t)=>{for(let i=0;i<n;i++){const a=document.body.appendChild(document.createElement('a'));a.href=u+i;if(t)a.target='_blank'}};
if(q=='?mails')add(20,'mailto:a@b.example?subject=');if(q=='?links')add(20,'/linked?',1);if(q=='?app')add(1,'zoommtg:join?x=');
document.onclick=e=>{if(e.isTrusted)document.querySelectorAll('a').forEach(a=>a.click())};
if(q=='?later')setTimeout(()=>location='/dl',3000);if(q=='?print')setInterval(print,300)</script>""")
        elif p=='/readcookie': self.send("<title>x</title><script>document.title='cookie=['+document.cookie+']'</script>")
        elif p=='/js': self.send("<title>js-off</title><script>document.title='js-on'</script>")
        elif p=='/dl': self.send('date,amount\n1,2\n',[('Content-Disposition','attachment; filename="../statement.csv"')],'text/csv')
        elif p=='/popup': self.send("""<title>opener</title><body style=margin:0><button style="width:700px;height:500px" onclick="window.open('/child','w','width=400,height=300')">open</button>
<script>addEventListener('message',e=>document.title='got '+e.data)</script>""")
        elif p=='/child': self.send("<title>child</title><script>opener.postMessage('reply-from-popup','*');setTimeout(()=>close(),1500)</script>")
        elif p=='/links': self.send('<title>links</title><body style=margin:0><a target=_blank href=/linked style="display:block;height:200px;background:#ccc">new tab</a><a target=_blank href=/dl style="display:block;height:200px;background:#999">download</a>')
        elif p=='/cookie': self.send('''<title>wait</title><div id=AcceptCookie>We use cookies</div><div id=content>Article</div><script>function r(){document.title='banner='+getComputedStyle(document.getElementById('AcceptCookie')).display+' content='+getComputedStyle(content).display}setInterval(r,500)</script>''')
        elif p=='/img': self.send(PAGE)
        elif p=='/clicks': self.send(CLICKS)
        elif p.startswith('/i/missing'): print('IMG', p, flush=True); self.send_error(404)
        elif p.startswith('/i/'):
            print('IMG', p, flush=True)
            if p.endswith('.svg'): self.send('<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20"><circle cx="10" cy="10" r="9"/></svg>',ctype='image/svg+xml')
            else:
                self.send_response(200); self.send_header('Content-Type','image/png'); self.send_header('Cache-Control','no-store'); self.end_headers(); self.wfile.write(png(60,40))
        elif p=='/article':
            para=''.join('<p>Paragraph %d. The quick brown fox jumps over the lazy dog, and then keeps running through a long, detailed, comfortable story about it.</p>'%i for i in range(12))
            self.send('<html><head><title>Test Article</title><link rel=stylesheet href=/art.css></head><body><nav><a href=/a>menu one</a> <a href=/b>menu two</a></nav><div class=sidebar>BUY THINGS</div><article><h1>Test Article</h1>'+para+'<img src=/i/article.png width=300 height=200></article><script>document.title="SCRIPTS RAN"</script></body></html>', [('Content-Security-Policy',"style-src 'self'")])
        elif p=='/third': self.send('<title>third</title><body style=margin:0><iframe src=http://localhost:8765/frame width=400 height=120></iframe><script src=http://localhost:8765/third.js></script>')
        elif p in ('/frame','/third.js'):
            print('REQ', p, flush=True); self.send('<p>inside the frame</p>' if p=='/frame' else '1;', ctype='text/html' if p=='/frame' else 'application/javascript')
        elif p=='/embeds': self.send('<title>embeds</title><p>An article with two embedded videos</p><iframe width=560 height=315 src=https://www.youtube.com/embed/jNQXAC9IVRw></iframe><iframe width=560 height=315 src=https://www.youtube.com/embed/CwRZF1h-8CI></iframe>')
        elif p=='/third2': self.send('<title>third2</title><body style=margin:0><iframe src=http://localhost:8765/frame2 width=400 height=120></iframe>')
        elif p=='/frame2': print('REQ', p, flush=True); self.send('<p>second frame</p>')
        elif p=='/light': self.send('<title>x</title><body><h1>A light page</h1><p>Some <a href=/a>linked</a> text.</p><div style="background:#222;color:#fff;padding:8px;width:300px">A dark box inside</div><img src=/i/pic.png width=200 height=80><button>A button</button><script>onload=()=>setTimeout(()=>document.title="inverted="+document.documentElement.hasAttribute("data-sw-dark"),2000)</script>')
        elif p=='/darksite': self.send('<title>x</title><body style="background:#101010;color:#ddd"><h1>Already dark</h1><script>onload=()=>setTimeout(()=>document.title="inverted="+document.documentElement.hasAttribute("data-sw-dark"),2000)</script>')
        elif p=='/own': self.send('<title>x</title><style>@media(prefers-color-scheme:dark){body{background:#123;color:#eee}}</style><body><h1>Has its own dark theme</h1><script>onload=()=>setTimeout(()=>document.title="inverted="+document.documentElement.hasAttribute("data-sw-dark")+" prefersDark="+matchMedia("(prefers-color-scheme: dark)").matches,2000)</script>')
        elif p=='/themed': self.send('<title>x</title><body><h1>Heading</h1><div id=c></div><img src=/slow.png><script>onload=()=>{setTimeout(()=>{document.title="inverted="+document.documentElement.hasAttribute("data-sw-dark")},3000)};setTimeout(()=>{document.body.style.cssText="background:#111;color:#ddd";c.innerHTML="<p style=font-size:30px>Themed text paragraph</p>".repeat(12)},400)</script>')
        elif p=='/slow.png':
            import time; time.sleep(2); self.send_response(200); self.send_header('Content-Type','image/png'); self.end_headers(); self.wfile.write(png(20,20))
        elif p.startswith('/pic?'):
            k,_,cors=p[5:].partition('&'); print('PIC', k, flush=True)
            if k=='missing': return self.send_error(404)
            if k=='login':
                self.send_response(401); self.send_header('WWW-Authenticate','Basic realm="icon"'); self.send_header('Content-Length','0'); self.end_headers(); return
            self.send_response(200); self.send_header('Content-Type','image/x-icon')
            if cors: self.send_header('Access-Control-Allow-Origin','*')
            self.end_headers()
            try:
                if k=='endless':
                    n=0; part=icon('png')+bytes(65536)
                    while n<4e7: self.wfile.write(part); n+=len(part); __import__('time').sleep(.01)
                else: self.wfile.write(icon(k))
            except OSError: pass
            if k=='endless': print('ENDLESS stopped after %d MB'%(n/1e6), flush=True)
        elif p.startswith('/icon?'):
            k=p[6:]; other='http://'+('127.0.0.1' if 'localhost' in self.headers['Host'] else 'localhost')+':8765'
            href={'other':other+'/pic?png','othercors':other+'/pic?png&cors','csp':'/pic?png','svg':'/x.svg','changed':'/favicon.ico'}.get(k,'/pic?'+k)
            self.send('<title>icon %s</title><link rel="shortcut icon" href="%s">'%(k,href)+("<script>setTimeout(()=>{document.querySelector('link').href='/pic?png';document.title='changed'},12000)</script>" if k=='changed' else ''),
                      [('Content-Security-Policy',"default-src 'none'")] if k=='csp' else [])
        elif p=='/favicon.ico':
            print('FAV', flush=True); self.send_response(200); self.send_header('Content-Type','image/png'); self.end_headers(); self.wfile.write(png(32,32))
        elif p=='/redir': self.send_response(302); self.send_header('Location','http://localhost:8765/bad'); self.end_headers()
        elif p=='/bad': print('REQ /bad', flush=True); self.send('<title>BAD PAGE LOADED</title>bad')
        elif p=='/links2': self.send('<title>links2</title><body style=margin:0><a href="http://localhost:8765/bad" style="display:block;height:200px;background:#ccc">to bad</a>')
        elif p=='/framer': self.send('<title>framer</title><p>page with a frame</p><iframe src="http://localhost:8765/bad"></iframe>')
        elif p=='/errlink': print('REQ', p, flush=True); self.send('<title>errlink</title><iframe src=/errframe></iframe>')
        elif p.startswith('/tried'): print('REQ', p, flush=True); self.send('ok')
        elif p=='/openwarn': self.send('''<title>openwarn</title><body style="height:600px" onclick="w=window.open('http://evil.test/x');setTimeout(()=>{try{for(const l of w.document.links)if(!/back$/.test(l.href))w.location=l.href;document.title='key read '+w.document.links.length}catch(e){document.title='refused'};new Image().src='/tried-'+document.title.replace(/ /g,'-')},3000)">click''')
        elif p=='/getform': self.send('<title>getform</title><form action=/getform2><input name=ref value=ORDER-77></form><script>setTimeout(()=>document.forms[0].submit(),900)</script>')
        elif p=='/upform': self.send('<title>upform</title><form action=/up method=post enctype=multipart/form-data><input type=file name=f style="position:fixed;left:20px;top:20px;width:300px;height:40px"></form><script>document.querySelector("input").onchange=()=>document.forms[0].submit()</script>')
        elif p.startswith('/getform2'): self.send('<title>form got '+self.path.split('?')[-1]+'</title>')
        elif p=='/cutdl':
            self.send_response(200); self.send_header('Content-Type','application/octet-stream'); self.send_header('Content-Length','1000000'); self.end_headers(); self.wfile.write(b'x'*5000); self.close_connection=True
        elif p=='/errframe': self.send('<script>setTimeout(()=>location="sparrow-error:retry",800)</script>')
        elif p=='/evil': self.send('<title>evil</title><body style=margin:0><a href="sparrow-bench:no-jit" style="display:block;height:300px;background:#ccc">free prize</a><script>setTimeout(()=>location="sparrow-bench:system-allocator",800)</script>')
        elif p=='/form': self.send("<title>form</title><input autofocus type=password>")
        elif p.endswith('.js'): self.send('1;',ctype='application/javascript')
        else: self.send('<title>page %s</title><h1>%s</h1>'%(p,p))
http.server.ThreadingHTTPServer(('127.0.0.1',8765),H).serve_forever()
