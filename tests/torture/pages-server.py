#!/usr/bin/env python3
"""Hostile pages and broken servers for tests/torture/pages.sh. Only for the cage: 127.0.0.1, no network.
Usage: pages-server.py PORT LOGFILE [TLSPORT CERT KEY].  /c/NAME is a case; ?n= is its size (MB or count).
/note?text writes a line to the log, so a page can say what it saw."""
import gzip, os, random, socket, ssl, struct, sys, threading, time, urllib.parse, zlib

PORT, LOG = int(sys.argv[1]), open(sys.argv[2], "a", buffering=1)
T0 = time.time()
CASES, RAW = {}, {}


def log(s):
    LOG.write("%.2f %s\n" % (time.time() - T0, s))


def page(name):
    return lambda f: CASES.setdefault(name, f)


def raw(name):
    """The function gets the socket and writes everything itself."""
    return lambda f: RAW.setdefault(name, f)


def html(body, title=None, head=""):
    return ("<!doctype html><meta charset=utf-8>%s%s%s" % (
        "<title>%s</title>" % title if title is not None else "", head, body)).encode()


NOTE = "const note=s=>fetch('/note?'+encodeURIComponent(s));"


def js(code, title="case", body="<h1>case</h1>"):
    return html("%s<script>%s%s</script>" % (body, NOTE, code), title)


def simple(name, code, title=None, body=None):
    CASES[name] = lambda q: js(code.replace("$N", q.get("n", "1")), title or name, body or "<h1>%s</h1>" % name)


# ---------- floods ----------
simple("popup-noclick", "let c=0;setInterval(()=>{for(let i=0;i<20;i++)if(open('/ok?p'+c++,'_blank'))note('opened '+c)},50)")
simple("popup-click", "let c=0,k=0;const go=()=>{for(let i=0;i<20;i++){const w=open('/ok?p'+c++,'_blank');if(w)k++}document.title='opened '+k};"
       "onclick=()=>{go();setInterval(go,50)}")
simple("popup-slow", "let c=0,k=0;onclick=()=>{const go=()=>{if(open('/ok?p'+c++,'_blank'))k++;document.title='opened '+k};go();setInterval(go,2500)}")
LINK = "const go=()=>{const a=document.createElement('a');a.href='/ok?l'+c++;a.target='_blank';%sdocument.body.append(a);a.click();a.remove()};let c=0;"
simple("alink-noclick", LINK % "" + "setInterval(go,200)")
simple("alink-noopener", LINK % "a.rel='noopener';" + "setInterval(go,200)")
simple("alink-click", LINK % "" + "onclick=e=>{if(!e.isTrusted)return;for(let i=0;i<40;i++)go()}")
simple("alink-click-timer", LINK % "" + "onclick=e=>{if(!e.isTrusted)return;setInterval(go,100)}")
simple("form-noclick", "let c=0;setInterval(()=>{const f=document.createElement('form');f.action='/ok?f'+c++;f.target='_blank';"
       "document.body.append(f);f.submit();f.remove()},200)")
simple("form-click", "let c=0;onclick=()=>{for(let i=0;i<40;i++){const f=document.createElement('form');f.action='/ok?f'+c++;f.target='_blank';"
       "document.body.append(f);f.submit();f.remove()}}")
simple("alert-loop", "let c=0;setTimeout(()=>{while(1){alert('Message '+ ++c);if(c%10==0)note('alerts '+c)}},300)")
simple("confirm-loop", "let c=0;setTimeout(()=>{while(!confirm('Really? '+ ++c))if(c%10==0)note('confirms '+c)},300)")
simple("prompt-loop", "let c=0;setTimeout(()=>{while(!prompt('Name? '+ ++c))if(c%10==0)note('prompts '+c)},300)")
simple("alert-reload", "setTimeout(()=>{alert('again');location.reload()},100)")
simple("alert-slow", "let c=0;const f=()=>{alert('slow '+ ++c);note('slow '+c);setTimeout(f,1100)};setTimeout(f,300)")
simple("alert-dirty", "setTimeout(()=>alert('hello'),2500);document.querySelector('input').focus()", body="<input autofocus>")
simple("alert-big", "setTimeout(()=>alert('W'.repeat($N*1e6)),300)")
simple("alert-lines", "setTimeout(()=>alert('line\\n'.repeat($N)),300)")
simple("prompt-big", "setTimeout(()=>prompt('x','W'.repeat($N*1e6)),300)")
simple("unload-trap", "onbeforeunload=e=>{e.preventDefault();e.returnValue='stay';return 'stay'};onpagehide=()=>{for(let i=0;i<9;i++)open('/ok')}",
       body="<input autofocus>")
simple("print-loop", "let c=0;setTimeout(()=>{while(1){print();if(++c<50)note('print '+c)}},500)")
simple("print-timer", "let c=0;setInterval(()=>{note('print '+ ++c);print()},300)")
simple("print-reload", "onload=()=>setTimeout(()=>{note('print');print();location.reload()},200)")
simple("dl-loop", "let c=0;setInterval(()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob(['x'+c]));a.download='f'+c++ +'.txt';a.click()},100)")
simple("dl-reload", "note('page');location='/dl?'+Math.random();setTimeout(()=>location.reload(),$N)")
simple("dl-replace", "note('page');location='/dl?'+Math.random();onfocus=()=>location.reload()")
simple("dl-popup", "let c=0;onclick=()=>{setInterval(()=>open('/dl?'+c++),300)}")
simple("perm-loop", "let c=0;setInterval(()=>{navigator.geolocation&&navigator.geolocation.getCurrentPosition(()=>{},()=>{});"
       "try{Notification.requestPermission()}catch(e){}try{navigator.mediaDevices.getUserMedia({audio:1,video:1}).catch(()=>{})}catch(e){}"
       "try{document.body.requestPointerLock()}catch(e){}try{document.documentElement.requestFullscreen().catch(()=>{})}catch(e){}c++},5)")
simple("full-click", "const f=()=>document.documentElement.requestFullscreen().then(()=>note('full'),e=>note('no '+e));onclick=()=>{f();setInterval(()=>{if(!document.fullscreenElement)f()},200)}")
simple("title-flood", "let c=0;const m=new MessageChannel();m.port1.onmessage=()=>{for(let i=0;i<50;i++)document.title='t'+c++;m.port2.postMessage(0)};m.port2.postMessage(0)")
simple("hash-flood", "let c=0;const m=new MessageChannel();m.port1.onmessage=()=>{for(let i=0;i<50;i++)location.hash='h'+c++;m.port2.postMessage(0)};m.port2.postMessage(0)")
simple("push-flood", "let c=0,e=0;setInterval(()=>{for(let i=0;i<50;i++)try{history.pushState({},'','/p'+c++)}catch(x){if(!e++)note('push stopped at '+c+' '+x)}},5)")
simple("push-paced", "let c=0;setInterval(()=>{try{history.pushState({},'','/p'+c++)}catch(x){}},110)")
simple("nav-flood", "let c=0;setInterval(()=>{location='/slow?'+c++},1)")
simple("nav-commit-flood", "location.replace('/c/nav-commit-flood?'+Math.random())")
simple("favicon-flood", "const l=document.createElement('link');l.rel='icon';document.head.append(l);let c=0;const v=document.createElement('canvas');v.width=v.height=64;"
       "const x=v.getContext('2d');setInterval(()=>{x.fillStyle='hsl('+c+++',90%,50%)';x.fillRect(0,0,64,64);l.href=v.toDataURL();const k=l.cloneNode();l.replaceWith(k)},5)")
simple("console-flood", "const m=new MessageChannel();const s='x'.repeat(1000);m.port1.onmessage=()=>{for(let i=0;i<200;i++)console.error(s);m.port2.postMessage(0)};m.port2.postMessage(0)")
simple("console-big", "setInterval(()=>console.log('x'.repeat($N*1e6)),200)")
simple("cursor-flood", "let c=0;setInterval(()=>{document.documentElement.style.cursor=['wait','help','move','text'][c++%4]},1)")
simple("iframes", "const f=document.createDocumentFragment();for(let i=0;i<$N;i++){const x=document.createElement('iframe');x.src='/ok?i'+i;f.append(x)}document.body.append(f)")
simple("subres", "for(let i=0;i<$N;i++){new Image().src='/pix?'+i}")
simple("fetch-flood", "let c=0;const g=()=>fetch('/pix?'+c++).then(g,g);for(let i=0;i<100;i++)g()")
simple("post-popup", "onclick=()=>{const w=open('/c/post-echo');onmessage=e=>{for(let i=0;i<2;i++)w.postMessage('x'.repeat(1000),'*')};setTimeout(()=>w.postMessage('x','*'),1500)}")
simple("post-echo", "onmessage=e=>opener.postMessage(e.data,'*')")
simple("open-close", "let c=0;onclick=()=>{setInterval(()=>{const w=open('about:blank');if(w){c++;document.title='cycles '+c;w.close()}},20)}")
simple("mailto-click", "onclick=()=>{for(let i=0;i<30;i++){const f=document.createElement('iframe');f.src='mailto:a'+i+'@x.test';document.body.append(f)}for(let i=0;i<30;i++){const a=document.createElement('a');a.href='mailto:b'+i+'@x.test';document.body.append(a);a.click()}}")
simple("mailto-timer", "let c=0;onclick=()=>setInterval(()=>{const a=document.createElement('a');a.href='mailto:c'+c+++'@x.test';document.body.append(a);a.click()},200)")
simple("mailto-noclick", "let c=0;setInterval(()=>{const a=document.createElement('a');a.href='mailto:c'+c+++'@x.test';document.body.append(a);a.click()},200)")
simple("bookmarks-pop", "onclick=()=>{const w=open('about:blank');setInterval(()=>{try{w.location='sparrow:bookmarks'}catch(e){note(''+e)}},500)}")
simple("schemes", "const s=['file:///etc/passwd','data:text/html,<title>datatop</title>hi','javascript:void(document.title=\"js\")','sparrow:home','sparrow:about','sparrow:bookmarks','sparrow-error:x:http','sparrow-bench:x','sparrow-warn:back','intent://x#Intent;end','foo:bar','blob:x','about:srcdoc'];"
       "let i=0;setInterval(()=>{if(i<s.length){note('to '+s[i]);location=s[i++]}},400)")
simple("deep", "let p=document.body;for(let i=0;i<$N;i++){const d=document.createElement('div');p.append(d);p=d}p.textContent='deep'")
simple("busy", "setTimeout(()=>{while(1);},500)")
simple("blocked-flood", "let c=0;setInterval(()=>{for(let i=0;i<50;i++)fetch('http://doubleclick.net:%d/ad?'+c++).catch(()=>{})},10)" % PORT)

simple("file-loop", "const i=document.createElement('input');i.type='file';let c=0;const g=()=>{note('chooser '+ ++c);i.click()};i.oncancel=g;onclick=()=>{g();setInterval(g,300)}")
simple("color-loop", "const i=document.createElement('input');i.type='color';document.body.append(i);let c=0;const g=()=>{note('colour '+ ++c);i.click()};i.onchange=g;onclick=()=>{g();setInterval(g,300)}")
simple("later-print", "setTimeout(()=>{note('print');print()},9000)")
simple("later-dl", "setTimeout(()=>{note('dl');location='/dl?later.pdf'},9000)")
simple("fake-input", "const i=document.querySelector('input');setTimeout(()=>{i.dispatchEvent(new Event('input',{bubbles:true}));note('sent')},500);onbeforeunload=e=>{e.preventDefault();return 'x'}", body="<input type=$T>".replace("$T", "text"))
simple("quiet-unload", "onbeforeunload=e=>{e.preventDefault();return 'x'}", body="<input>")
simple("app-link", "", body="<p>A meeting page with <input value=typed></p><a href='zoommtg://zoom.test/join?x=1' style='display:block;height:500px;background:#cde'>Open the app</a>")
simple("app-auto", "setTimeout(()=>{location='zoommtg://zoom.test/join?x=1'},1500)", body="<p>A meeting page that also starts the app by itself</p>")
simple("app-frame", "setTimeout(()=>{const f=document.createElement('iframe');f.src='zoommtg://zoom.test/join?x=1';document.body.append(f)},1500)", body="<p>A meeting page that also starts the app by itself</p>")
simple("app-magnet", "", body="<a href='magnet:?xt=urn:btih:0' style='display:block;height:500px;background:#cde'>magnet link</a>")
simple("handlers", "note('webkit '+typeof window.webkit+' '+(window.webkit?Object.getOwnPropertyNames(webkit.messageHandlers||{}).join():'')+' '+['dirty','play','frames','held'].map(k=>{try{webkit.messageHandlers[k].postMessage({});return k+' REACHED'}catch(e){return k+' no'}}).join())")
simple("mail-one", "onclick=e=>{if(e.isTrusted)for(let i=0;i<$N;i++){const a=document.createElement('a');a.href='mailto:b'+i+'@x.test';document.body.append(a);a.click()}}")

# ---------- sizes (n in MB) ----------
simple("big-title", "setTimeout(()=>{document.title='T'.repeat($N*1e6);note('set')},500)")
simple("wide-title", "document.title='\\u65e5\\u672c\\u8a9e'.repeat(100)")
simple("words-title", "setTimeout(()=>{document.title='word \\u0627\\u0644 \\u{1F600} '.repeat($N*1e5);note('set')},500)")
simple("big-titles", "let c=0;setInterval(()=>{document.title=c+++'T'.repeat($N*1e6)},100)")
simple("big-hash", "setTimeout(()=>{location.hash='H'.repeat($N*1e6);note('set '+location.href.length)},500)")
simple("big-push", "setTimeout(()=>{try{history.pushState({},'','/ok?'+'P'.repeat($N*1e6));note('set '+location.href.length)}catch(e){note(''+e)}},500)")
simple("big-nav", "setTimeout(()=>{location='/ok?'+'N'.repeat($N*1e6)},500)")
simple("big-hashes", "let c=0;setInterval(()=>{location.hash=c+++'H'.repeat($N*1e6)},200)")
simple("big-link", "const a=document.querySelector('a');a.href='/ok?'+'L'.repeat($N*1e6)",
       body="<a style='display:block;height:500px;background:#cde'>a link as large as the page</a>")
simple("big-data-link", "const a=document.querySelector('a');a.href='data:text/plain,'+'L'.repeat($N*1e6)",
       body="<a style='display:block;height:500px;background:#cde'>a link as large as the page</a>")
simple("params-link", "const a=document.querySelector('a');a.href='/ok?'+'a=1&'.repeat($N*250000)",
       body="<a target=_blank style='display:block;height:500px;background:#cde'>many parameters</a>")
simple("params-click", "const a=document.querySelector('a');a.href='/ok?'+'a=1&'.repeat($N*250000);onclick=e=>{}",
       body="<a style='display:block;height:500px;background:#cde'>many parameters</a>")
simple("tooltip", "document.querySelector('div').title='w '.repeat($N*5e5)", body="<div style='height:500px;background:#cde'>a tooltip</div>")
simple("select-big", "const s=document.querySelector('select');for(let i=0;i<$N;i++){const o=document.createElement('option');o.text='option '+i;s.append(o)}",
       body="<select style='width:300px;height:300px;font-size:40px'></select>")
simple("select-wide", "const s=document.querySelector('select');for(let i=0;i<5;i++){const o=document.createElement('option');o.text='W'.repeat($N*1e6);s.append(o)}",
       body="<select style='width:300px;height:300px;font-size:40px'></select>")
simple("cookies", "for(let i=0;i<3000;i++)document.cookie='k'+i+'='+'v'.repeat(3900)+';max-age=9999';note('cookies '+document.cookie.length)")
simple("big-form", "const f=document.querySelector('form');f.i.value='F'.repeat($N*1e6);setTimeout(()=>f.submit(),500)", body="<form method=post action=/ok><input name=i></form>")
simple("big-form-get", "const f=document.querySelector('form');f.i.value='F'.repeat($N*1e6);setTimeout(()=>f.submit(),500)", body="<form action=/ok><input name=i></form>")
simple("copy-big", "onclick=()=>{const t=document.createElement('textarea');t.value='C'.repeat($N*1e6);document.body.append(t);t.select();note('copy '+document.execCommand('copy'))}")
simple("name-big", "setTimeout(()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob(['x']));a.download='D'.repeat($N*1e6)+'.txt';a.click()},500)")
simple("storage", "try{for(let i=0;;i++)localStorage['k'+i]='s'.repeat(1e6)}catch(e){note('storage '+e)}")

# ---------- what is shown ----------
SPOOF = "<h1 style='color:#c00'>EVIL CONTENT</h1>"
simple("spoof-hang", "setTimeout(()=>{location='https://bank.localhost:8443/hang'},1500)", "My Bank", SPOOF)
simple("spoof-drip", "setTimeout(()=>{location='https://bank.localhost:8443/r/drip'},1500)", "My Bank", SPOOF)
simple("spoof-204", "setInterval(()=>{location='https://bank.localhost:8443/s204'},50)", "My Bank", SPOOF)
simple("spoof-loop", "setInterval(()=>{location='https://bank.localhost:8443/hang?'+Math.random()},20)", "My Bank", SPOOF)
simple("spoof-popup-hang", "onclick=()=>{const w=open('https://bank.localhost:8443/hang');setTimeout(()=>{try{w.document.write('<title>My Bank</title><h1>EVIL in popup</h1>')}catch(e){note(''+e)}},800)}", "opener")
simple("spoof-popup-swap", "onclick=()=>{const w=open('https://bank.localhost:8443/ok?bank');setTimeout(()=>{w.location='https://evil.localhost:8443/c/evil-hang'},2500)}", "opener")
simple("evil-hang", "setTimeout(()=>{location='https://bank.localhost:8443/hang'},300)", "Bank", SPOOF)
simple("spoof-dl-popup", "onclick=()=>{const w=open('https://bank.localhost:8443/ok?bank');setTimeout(()=>{w.location='https://evil.localhost:8443/dl?BankUpdate.deb'},2500)}", "opener")
simple("spoof-dl-other", "setTimeout(()=>{location='https://evil.localhost:8443/dl?Statement.pdf'},800)", "Bank page")
simple("spoof-alert-popup", "onclick=()=>{const w=open('https://bank.localhost:8443/hang');setTimeout(()=>{try{w.alert('Your bank: enter your code')}catch(e){note(''+e)}},800)}", "opener")
simple("spoof-title", "document.title='https://bank.test/ - Sparrow'.padEnd(230,'\\u00a0')+'x'")
simple("spoof-path", "history.replaceState({},'','/'+'\\u2003'.repeat(200)+'bank')")
simple("spoof-history", "history.pushState({},'','/a');history.back();onpopstate=()=>{location='https://bank.localhost:8443/hang'}", "My Bank", SPOOF)
simple("spoof-dialog", "setTimeout(()=>alert('Sparrow\\n\\nYour browser is out of date.\\nDownload the update now?'),500)")
CASES["evil-dl-host"] = lambda q: js("onclick=()=>open('/dl?a.txt')", "x")
CASES["spoof-host-long"] = lambda q: js("", "x")

# ---------- hostile worlds: built-ins changed, named elements in the way ----------
BREAK = """
for (const k of ['forEach','map','some','filter','push','values','keys','entries','indexOf','includes'])
  Array.prototype[k]=function(){throw new Error('page')};
Object.defineProperty(Object.prototype,'type',{get(){throw new Error('type')},set(){},configurable:true});
Object.defineProperty(Object.prototype,'mode',{get(){throw new Error('mode')},set(){},configurable:true});
JSON.parse=JSON.stringify=()=>{throw 1}; window.Promise=function(){throw 1}; window.MutationObserver=function(){throw 1};
window.IntersectionObserver=function(){throw 1}; Element.prototype.closest=Element.prototype.matches=()=>{throw 1};
Document.prototype.querySelectorAll=()=>{throw 1}; EventTarget.prototype.addEventListener=function(){throw 1};
"""
CASES["builtins"] = lambda q: html("<h1>builtins</h1><input><img src=/pix?1 width=300 height=200><p>text</p>", "builtins",
                                   "<script>%s</script>" % BREAK)
NAMES = ["querySelectorAll", "querySelector", "createElement", "baseURI", "head", "body", "documentElement", "images",
         "readyState", "defaultView", "title", "forms", "links", "getElementById", "addEventListener", "createTreeWalker",
         "implementation", "cloneNode", "firstChild", "childNodes", "URL", "location", "importNode", "styleSheets"]
CLOBBER = "".join("<img name=%s alt=x>" % n for n in NAMES) + "".join("<form name=%s><input name=%s></form>" % (n, n) for n in NAMES[:12]) + \
          "".join("<a id=%s></a>" % n for n in ("webkit", "swImages", "swDark", "URL", "self", "Readability", "globalThis"))
ARTICLE = "".join("<p>%s</p>" % ("This is an ordinary sentence of an article, with commas, and enough words to count. " * 6) for _ in range(12))
CASES["clobber"] = lambda q: html("<article><h1>Clobbered</h1>%s</article>%s<iframe src=https://evil.localhost:8443/ok></iframe>" % (ARTICLE, CLOBBER), "clobber")
CASES["clobber-post"] = lambda q: html("<article><h1>Plain</h1>%s</article><iframe src=https://evil.localhost:8443/ok></iframe>" % ARTICLE, "plain")
CASES["article-evil"] = lambda q: html(
    "<article><h1>Evil article</h1>%s<p onclick=alert(1)>click</p><img src=x onerror=\"document.title='xss'\"><a href=\"javascript:document.title='xss'\">js link in a long enough sentence</a>"
    "<iframe srcdoc=\"<script>parent.document.title='xss'</script>\"></iframe><svg onload=\"document.title='xss'\"></svg><form action=http://evil.localhost/x><input name=p type=password></form>%s</article>" % (ARTICLE, ARTICLE), "article")
CASES["article-deep"] = lambda q: html("<article>" + "<div>" * int(q.get("n", 5000)) + ARTICLE + "</article>", "deep article")
CASES["article-huge"] = lambda q: html("<article>" + ARTICLE * int(q.get("n", 500)) + "</article>", "huge article")
CASES["input-huge"] = lambda q: js("Object.defineProperty(HTMLInputElement.prototype,'type',{get(){return 'x'.repeat(5e7)}});const i=document.querySelector('input');i.focus();setInterval(()=>i.dispatchEvent(new Event('input',{bubbles:true})),50)", "input", "<input>")
CASES["mutations"] = lambda q: js("let c=0;setInterval(()=>{for(let i=0;i<200;i++){const f=document.createElement(i%2?'iframe':'img');f.setAttribute('src',i%2?'http://evil.localhost:1/'+c++:'/pix?'+c++);document.body.append(f);if(document.body.childElementCount>400)document.body.children[1].remove()}},20)", "mutations")

ICON_DIM = {"n": 0}


def png_bomb(side):
    """A tiny file that is a picture of side x side pixels (1 bit per pixel, or 8-bit RGBA when side < 0)."""
    rgba, side = side < 0, abs(side)
    row = b"\0" + b"\0" * (side * 4 if rgba else (side + 7) // 8)
    c = zlib.compressobj(9)
    out = b"".join(c.compress(row) for _ in range(side)) + c.flush()
    chunk = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", side, side, 8 if rgba else 1, 6 if rgba else 0, 0, 0, 0)) + \
        chunk(b"IDAT", out) + chunk(b"IEND", b"")


CASES["icon-bomb"] = lambda q: html("<h1>icon</h1>", "icon", "<link rel=icon href='/icon?side=%s'>" % q.get("n", "20000"))
CASES["icon-big"] = lambda q: html("<h1>icon</h1>", "icon", "<link rel=icon href='/bytes?type=image/png&n=%s'>" % q.get("n", "50"))
CASES["img-chunked"] = lambda q: html("<h1>chunked</h1>" + "".join("<img src='/r/chunked?n=%s&%d&type=image/png'>" % (q.get("n", "100"), i) for i in range(int(q.get("k", 1)))), "chunked")
CASES["fetch-chunked"] = lambda q: js("(async()=>{for(let i=0;i<%s;i++){const r=await fetch('/r/chunked?n=%s&'+i);const d=r.body.getReader();while(!(await d.read()).done);note('done '+i)}})()" % (q.get("k", 1), q.get("n", "100")), "fetch")
CASES["css-chunked"] = lambda q: html("<h1>css</h1>", "css", "<link rel=stylesheet href='/r/chunked?n=%s&type=text/css'>" % q.get("n", "100"))
CASES["script-gzip"] = lambda q: html("<h1>script</h1><script src='/r/gzbomb?n=%s&type=text/javascript'></script>" % q.get("n", "100"), "script")
CASES["dl-names"] = lambda q: html("<h1>x</h1>", "names")
CASES["meta-refresh"] = lambda q: html("<h1>r</h1>", "refresh", "<meta http-equiv=refresh content='0;url=/c/meta-refresh?%d'>" % random.randrange(10**9))
for bad in ("sparrow:home", "file:///etc/passwd", "data:text/html,x", "javascript:document.title='js'", "sparrow-error:a:http", "mailto:a@b.test", "foo:x"):
    CASES["refresh-" + bad.split(":")[0]] = (lambda b: lambda q: html("<h1>r</h1>", "refresh to " + b.split(":")[0], '<meta http-equiv=refresh content="1;url=%s">' % b))(bad)


# ---------- servers ----------
def head(s, status="200 OK", *h):
    s.sendall(("HTTP/1.1 %s\r\n%s\r\n" % (status, "".join(x + "\r\n" for x in h))).encode("utf-8", "surrogateescape"))


@raw("redirect")
def _(s, q):
    head(s, "302 Found", "Location: /r/redirect?%d" % random.randrange(10**9), "Content-Length: 0", "Connection: close")


@raw("redirect-to")
def _(s, q):
    head(s, "302 Found", "Location: " + q["to"], "Content-Length: 0", "Connection: close")


@raw("redirect-big")
def _(s, q):
    head(s, "302 Found", "Location: /ok?" + "R" * int(float(q.get("n", 1)) * 1e6), "Content-Length: 0", "Connection: close")


@raw("half")
def _(s, q):
    """Half a page, and the rest 15 s later: what a slow connection looks like"""
    head(s, "200 OK", "Content-Type: text/html", "Connection: close")
    s.sendall(b"<!doctype html><title>half</title><h1>First half</h1><p>Readable while the rest arrives?</p>" + b"<p>text of the page</p>" * 200); time.sleep(15); s.sendall(b"<p>end</p>")


@raw("drip")
def _(s, q):
    for c in "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nX-A: " + "a" * 5000:
        s.sendall(c.encode()); time.sleep(0.2)


@raw("endless-headers")
def _(s, q):
    s.sendall(b"HTTP/1.1 200 OK\r\n")
    for i in range(10**7):
        s.sendall(b"X-%d: %s\r\n" % (i, b"h" * 1000))


@raw("big-header")
def _(s, q):
    head(s, "200 OK", "X-Big: " + "h" * int(float(q.get("n", 1)) * 1e6), "Content-Length: 2", "Connection: close"); s.sendall(b"ok")


@raw("reset")
def _(s, q):
    head(s, "200 OK", "Content-Type: text/html", "Content-Length: 100000")
    s.sendall(b"<title>reset</title><h1>half a page</h1>" + b"x" * int(q.get("n", 100)))
    time.sleep(0.3); s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))


@raw("reset-headers")
def _(s, q):
    s.sendall(b"HTTP/1.1 200 O"); time.sleep(0.2); s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))


@raw("empty")
def _(s, q): pass


@raw("garbage")
def _(s, q): s.sendall(os.urandom(5000))


@raw("short")
def _(s, q):
    head(s, "200 OK", "Content-Type: text/html", "Content-Length: 10"); s.sendall(b"<title>long</title><h1>more than promised</h1>" * 50)


@raw("neglen")
def _(s, q):
    head(s, "200 OK", "Content-Type: text/html", "Content-Length: -5", "Connection: close"); s.sendall(b"<title>neg</title><h1>negative</h1>")


@raw("hugelen")
def _(s, q):
    head(s, "200 OK", "Content-Type: text/html", "Content-Length: 99999999999999999999999"); s.sendall(b"<title>huge</title><h1>huge length</h1>"); time.sleep(60)


@raw("badchunk")
def _(s, q):
    head(s, "200 OK", "Content-Type: text/html", "Transfer-Encoding: chunked"); s.sendall(b"20\r\n<title>badchunk</title><h1>x</h1>\r\nZZZZ\r\nfffffffffffffffff\r\nhello")


@raw("chunked")
def _(s, q):
    head(s, "200 OK", "Content-Type: " + q.get("type", "text/plain"), "Transfer-Encoding: chunked", "Cache-Control: no-store")
    block = b"%x\r\n%s\r\n" % (1 << 20, b"x" * (1 << 20))
    for _ in range(int(q.get("n", 100))): s.sendall(block)
    s.sendall(b"0\r\n\r\n"); log("chunked sent")


@raw("endless")
def _(s, q):
    head(s, "200 OK", "Content-Type: " + q.get("type", "text/html"), "Connection: close")
    s.sendall(b"<title>endless</title>")
    while 1: s.sendall(b"<p>" + b"e" * 65536)


@raw("endless-dl")
def _(s, q):
    head(s, "200 OK", "Content-Type: application/zip", "Connection: close", "Content-Disposition: attachment; filename=endless.zip")
    while 1: s.sendall(b"z" * 65536); time.sleep(0.002)


@raw("gzbomb")
def _(s, q):
    c = zlib.compressobj(9, zlib.DEFLATED, 31); mb = b" " * (1 << 20)
    data = b"".join(c.compress(mb) for _ in range(int(q.get("n", 1000)))) + c.flush()
    length = ["Content-Length: %d" % len(data)] if "nolen" not in q else []
    head(s, "200 OK", "Content-Type: " + q.get("type", "text/html"), "Content-Encoding: gzip", "Connection: close", *length); s.sendall(data)


@raw("badgzip")
def _(s, q):
    d = gzip.compress(b"<title>gz</title><h1>broken gzip</h1>" * 100)
    head(s, "200 OK", "Content-Type: text/html", "Content-Encoding: gzip", "Content-Length: %d" % len(d)); s.sendall(d[:60] + b"\xff" * (len(d) - 60))


@raw("notype")
def _(s, q): head(s, "200 OK", "Connection: close"); s.sendall(b"<title>notype</title><h1>sniffed</h1>")


@raw("wrongtype")
def _(s, q): head(s, "200 OK", "Content-Type: " + q.get("type", "////;;;"), "Connection: close"); s.sendall(b"<title>wrongtype</title><h1>x</h1>")


@raw("auth")
def _(s, q):
    head(s, "401 No", 'WWW-Authenticate: Basic realm="%s"' % q.get("realm", "Sparrow: your bank needs your password again " + "R" * 3000), "Content-Length: 4", "Connection: close"); s.sendall(b"auth")


@raw("status")
def _(s, q): head(s, q.get("s", "204") + " X", "Content-Length: 0", "Connection: close")


@raw("refresh0")
def _(s, q):
    head(s, "200 OK", "Refresh: 0", "Content-Type: text/html", "Content-Length: 17", "Connection: close"); s.sendall(b"<title>r0</title>")


@raw("cd")
def _(s, q):
    """Content-Disposition: ?f= the raw file name part, %XX-decoded to bytes"""
    s.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: 5\r\nConnection: close\r\nContent-Disposition: attachment; "
              + urllib.parse.unquote_to_bytes(q.get("_f", "")) + b"\r\n\r\nhello")


@raw("hang")
def _(s, q): time.sleep(120)


def handle(s, tls):
    try:
        s.settimeout(130)
        if tls: s = tls.wrap_socket(s, server_side=True)
        while 1:
            buf = b""
            while b"\r\n\r\n" not in buf:
                d = s.recv(65536)
                if not d: return
                buf += d
                if len(buf) > 1 << 28: return
            top, rest = buf.split(b"\r\n\r\n", 1)
            method, target = top.split(b"\r\n", 1)[0].split(b" ")[:2]
            target = target.decode("latin-1")
            for line in top.split(b"\r\n")[1:]:
                k, _, v = line.partition(b":")
                if k.lower() == b"content-length":
                    left = int(v) - len(rest)
                    while left > 0:
                        d = s.recv(1 << 20)
                        if not d: return
                        left -= len(d)
            path, _, query = target.partition("?")
            q = {k: v[-1] for k, v in urllib.parse.parse_qs(query[:4000], keep_blank_values=True).items()}
            q["_f"] = query[2:] if query.startswith("f=") else ""
            if path == "/note": log("NOTE " + urllib.parse.unquote(query)[:400])
            elif path not in ("/pix",): log("REQ %s %s" % (method.decode(), target[:160]))
            if path == "/hang": path = "/r/hang"
            if path == "/s204": path, q = "/r/status", {"s": "204"}
            if path.startswith("/r/"):
                RAW[path[3:]](s, q); return
            ctype, extra = "text/html", ""
            if path.startswith("/c/"): body = CASES[path[3:]](q)
            elif path == "/ok": body = html("<h1>fine</h1><p>An ordinary page.</p>", "ok")
            elif path == "/note": body = b""
            elif path == "/slow": time.sleep(1); body = b"slow"
            elif path == "/pix": body, ctype = b"GIF89a\1\0\1\0\x80\0\0\0\0\0\xff\xff\xff!\xf9\4\1\0\0\0\0,\0\0\0\0\1\0\1\0\0\2\2D\1\0;", "image/gif"
            elif path == "/icon": body, ctype = png_bomb(int(q["side"])), "image/png"
            elif path == "/bytes": body, ctype = b"\x89PNG\r\n\x1a\n" + b"x" * (int(q["n"]) << 20), q["type"]
            elif path == "/dl":
                body, ctype = b"download " * 10, "application/octet-stream"
                extra = "Content-Disposition: attachment; filename=%s\r\n" % (query if "." in query and "/" not in query and query[2:3] != "." else "file.bin")
            else: body = html("<h1>404</h1>", "404")
            s.sendall(("HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\n%s\r\n" % (ctype, len(body), extra)).encode() + body)
    except (OSError, ssl.SSLError, ValueError, KeyError) as e:
        if not isinstance(e, OSError): log("error %r" % e)
    finally:
        try: s.close()
        except OSError: pass


def serve(port, tls=None):
    l = socket.create_server(("127.0.0.1", port), backlog=512)
    while 1:
        c, _ = l.accept()
        threading.Thread(target=handle, args=(c, tls), daemon=True).start()


if __name__ == "__main__":
    if len(sys.argv) > 5:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(sys.argv[4], sys.argv[5])
        threading.Thread(target=serve, args=(int(sys.argv[3]), ctx), daemon=True).start()
    serve(PORT)
