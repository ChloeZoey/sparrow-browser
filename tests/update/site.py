#!/usr/bin/env python3
"""A pretend GitHub for the update tests: site.py PORT ZIP VERSION [KIND]
Prints what is asked for. KIND: one of the ways to go wrong below; the file FOLDER/kind changes it while running."""
import functools, hashlib, http.server, io, json, os, sys, zipfile
port, path, version = int(sys.argv[1]), sys.argv[2], sys.argv[3]
said = sys.argv[4] if len(sys.argv) > 4 else "good"
real = open(path, "rb").read()

def kind():
    try: return open(os.path.join(os.path.dirname(path), "kind")).read().strip() or said
    except OSError: return said

def forged(name=None, link=False, version_line=None, drop=None):
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(real)) as a, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as b:
        for i in a.infolist():
            if i.filename == drop or i.filename.endswith((".json", "sparrow/sparrow")): continue
            data = a.read(i)
            if version_line and i.filename == "sparrow/sparrow.c": data = b'#define SPARROW_VERSION "%s"\n' % version_line
            b.writestr(i.filename, data)
        if name: b.writestr(name, "bad")
        if link:
            i = zipfile.ZipInfo("sparrow/link"); i.external_attr = 0o120777 << 16; b.writestr(i, "/etc")
    return out.getvalue()

@functools.lru_cache(None)        # the same bytes each time, or the checksum is another
def file(k):
    return {"outside": lambda: forged("sparrow/../../evil"), "absolute": lambda: forged("/tmp/evil"), "link": lambda: forged(link=True),
            "elsewhere": lambda: forged("other/evil"), "other-version": lambda: forged(version_line=b"0.0.9"), "no-installer": lambda: forged(drop="sparrow/install.sh"),
            "not-a-zip": lambda: b"hello" * 1000}.get(k, lambda: real)()

class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, data, code=200):
        self.send_response(code); self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
    def do_GET(self):
        k = kind(); print("asked", self.path.split("?")[0], self.headers["User-Agent"], flush=True)
        if self.path.startswith("/repos/"):
            if k == "limit": return self.send(b'{"message":"API rate limit exceeded"}', 403)
            if k == "nonsense": return self.send(b"<html>sign in to this wifi</html>")
            if k == "object": return self.send(b'{"message":"moved"}')
            if k == "endless": return self.send(b"[" + b" " * (5 << 20))
            r = lambda v, names, **m: {"tag_name": "v" + v, "draft": False, "prerelease": True, "body": "x" * 3000, **m,
                "assets": [{"name": n, "digest": "sha256:" + hashlib.sha256(file(k)).hexdigest()} for n in names]}
            all = [r("0.1.2", ["sparrow-browser-0.1.2.zip"]), r(version, [f"sparrow-browser-{version}.zip"])]
            if k == "strange": all += [r('9;touch /tmp/evil', ["x"]), r("99.99999999", ["x"]), r("..", ["x"])]
            if k == "unfinished": all += [r("77.0", [])]
            if k == "draft": all += [r("78.0", ["sparrow-browser-78.0.zip"], draft=True)]
            if k == "no-checksum": del all[1]["assets"][0]["digest"]
            return self.send(json.dumps(all).encode())
        if self.path.endswith(f"/v{version}/sparrow-browser-{version}.zip"):
            data = file(k)
            if k == "damaged": data = data[:5000] + b"!" + data[5001:]
            if k == "cut": data = data[:len(data) // 2]
            return self.send(data, 404 if k == "gone" else 200)
        self.send(b"<title>release page</title>what is new")
http.server.ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
