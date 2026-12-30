#!/usr/bin/env python3
"""Convert Adblock Plus lists to WebKit content-blocker JSON.

Usage: make-filters.py [-o filters] [list.txt ...]
With no list files, two sets are downloaded and built:
  ads-N.json    EasyList + EasyPrivacy
  annoy-N.json  Fanboy's Annoyance list (cookie notices, popups, widgets)
Given list files, only the ads set is built from them.

Other modes:
  --security DIR       also fetch the phishing and malware host lists into DIR
  --security-only      fetch only those (they go stale within days)
  --clean-only DIR     fetch only the rules for cleaning addresses
  --custom ID SOURCE   build one list of the user's, from a URL or a file, in
                       ad-block or hosts-file format

Lists are from https://easylist.to, dual licensed GPL 3 / CC BY-SA 3.0
(Fanboy's list: CC BY 3.0).
The address cleaning rules (clean.rules) are those of the ClearURLs extension,
https://gitlab.com/ClearURLs/Rules, LGPL 3.

The output is split into shards so that compiling them needs less memory.
"""
import argparse, json, os, re, sys, time, urllib.request

LISTS = ["https://easylist.to/easylist/easylist.txt",
         "https://easylist.to/easylist/easyprivacy.txt"]
ANNOY = ["https://secure.fanboy.co.nz/fanboy-annoyance.txt"]
# Phishing and malware site lists from https://gitlab.com/malware-filter
SECURITY = {
    "phishing": "https://malware-filter.gitlab.io/malware-filter/phishing-filter-hosts.txt",
    "malware": "https://malware-filter.gitlab.io/malware-filter/urlhaus-filter-hosts.txt",
}
HOSTS_LINE = re.compile(r"^(?:0\.0\.0\.0|127\.0\.0\.1|::1?)\s+([^#]+)")       # one name or more
CLEAN = "https://rules2.clearurls.xyz/data.minify.json"
LOCAL = {"localhost", "localhost.localdomain", "local", "broadcasthost", "0.0.0.0",
         "ip6-localhost", "ip6-loopback"}
LIMIT = 150000         # rules the engine accepts in one list
SHARD = 12000          # block rules per output file
TYPES = {"script": "script", "image": "image", "stylesheet": "style-sheet",
         "font": "font", "media": "media", "popup": "popup",
         "xmlhttprequest": "raw", "websocket": "raw", "ping": "raw",
         "other": "raw", "subdocument": "document"}
DEFAULT_TYPES = ["script", "image", "style-sheet", "font", "media", "raw", "svg-document", "popup"]
# The few generic selectors worth their cost: they collapse the empty boxes that
# blocked ads leave behind.
GENERIC_HIDE = ["ins.adsbygoogle", "[id^=\"div-gpt-ad\"]", "[id^=\"google_ads_iframe\"]",
                ".ad-slot-container", ".top-banner-ad-container"]
HOST = re.compile(r"^[a-z0-9.-]+$")


class HttpsOnly(urllib.request.HTTPRedirectHandler):
    """A list must not be sent on to an address where it could be altered on the way."""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not newurl.lower().startswith("https://"):
            raise urllib.error.URLError("it leads to an address without encryption: " + newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


urllib.request.install_opener(urllib.request.build_opener(HttpsOnly))


def regex(pat):
    """ABP pattern -> the regex subset WebKit accepts (no alternation, no {})."""
    if not pat.isascii() or (len(pat) > 1 and pat[0] == "/" and pat[-1] == "/"):
        return None
    out, start, end = "", "", ""
    if pat.startswith("||"):
        start, pat = "^[a-z-]+://([^/?#]*\\.)?", pat[2:]
    elif pat.startswith("|"):
        start, pat = "^", pat[1:]
    if pat.endswith("|"):
        end, pat = "$", pat[:-1]
    pat = pat.strip("*")
    if "|" in pat or len(pat) < 3:
        return None
    # The engine's compiler takes twice as long for each further "^" in a row: 18 kept it busy
    # for minutes. Real rules have two at most, and are far shorter than this.
    if pat.count("^") > 8 or len(pat) > 1000:
        return None
    for c in pat:
        if c == "*":
            out += ".*"
        elif c == "^":
            out += "[^a-zA-Z0-9_.%-]"
        elif c in ".+?$(){}[]\\":
            out += "\\" + c
        else:
            out += c
    return start + out + end


def domains(spec, sep):
    inc, exc = [], []
    for d in spec.lower().split(sep):
        neg = d.startswith("~")
        d = d.lstrip("~")
        if not HOST.match(d):          # wildcard TLDs, regexes, non-ASCII
            return None
        (exc if neg else inc).append("*" + d)
    if inc and exc:                    # WebKit cannot express both
        return None
    return ("if-domain", inc) if inc else ("unless-domain", exc)


def network(line):
    allow = line.startswith("@@")
    if allow:
        line = line[2:]
    pat, _, opts = line.rpartition("$") if "$" in line else (line, "", "")
    trig, inc, exc, whole_page = {}, [], [], False
    for o in filter(None, opts.split(",")):
        neg, name = o.startswith("~"), o.lstrip("~")
        if name in TYPES:
            (exc if neg else inc).append(name)
        elif name == "third-party":
            trig["load-type"] = ["first-party" if neg else "third-party"]
        elif name.startswith("domain="):
            d = domains(name[7:], "|")
            if d is None:
                return None
            trig[d[0]] = d[1]
        elif name == "match-case":
            trig["url-filter-is-case-sensitive"] = True
        elif name == "document" and allow and not neg:
            whole_page = True
        else:                          # redirect, csp, removeparam, generichide...
            return None

    if whole_page:                     # @@||site^$document: allow everything there
        m = re.match(r"^\|\|([a-z0-9.-]+)\^?$", pat)
        if not m:
            return None
        return allow, {"trigger": {"url-filter": ".*", "if-domain": ["*" + m[1]]},
                       "action": {"type": "ignore-previous-rules"}}

    rx = regex(pat)
    if rx is None:
        return None
    trig["url-filter"] = rx

    if inc:
        types = {TYPES[t] for t in inc}
    elif exc:
        types = set(DEFAULT_TYPES) - {TYPES[t] for t in exc}
    else:
        types = set(DEFAULT_TYPES)
    # Never let a rule block a page the user navigates to: frames are only
    # blocked by third-party rules.
    if "document" in types and trig.get("load-type") != ["third-party"]:
        types.discard("document")
    if not types:
        return None
    trig["resource-type"] = sorted(types)
    return allow, {"trigger": trig,
                   "action": {"type": "ignore-previous-rules" if allow else "block"}}


def usable(sel):
    """Plain CSS only: no procedural or extension-specific selectors."""
    return sel.strip() and sel.isascii() and sel[0] not in "+^" and not re.search(
        r":(has|-abp|xpath|style|contains|matches|upward|remove)", sel)


def cosmetic(line):
    """Only site-specific hiding rules: thousands of generic selectors cost
    CPU and RAM on every page, which is the wrong trade on old hardware."""
    m = re.match(r"^([^#]+)##([^+^].*)$", line)
    if not m:
        return None
    sel = m[2]
    if not usable(sel):
        return None
    d = domains(m[1], ",")
    if d is None or d[0] != "if-domain":
        return None
    return {"trigger": {"url-filter": ".*", d[0]: d[1]},
            "action": {"type": "css-display-none", "selector": sel}}


def download(urls):
    lines = []
    for url in urls:
        body = fetch(url)
        if not body.startswith("[Adblock"):
            sys.exit("unexpected content from " + url)
        lines += body.splitlines()
    return lines


def convert(lines, generic_too):
    """Returns (block, hide, allow, skipped). generic_too also converts hiding
    rules that apply on every site, which is where cookie notices are."""
    block, hide, allow, skipped = [], [], [], 0
    generic, excepted = [], {}
    for line in lines:
        line = line.strip()
        if not line or line[0] in "![":
            continue
        if "#@#" in line:
            where, _, sel = line.partition("#@#")
            excepted.setdefault(sel, []).extend(
                "*" + d for d in where.split(",") if HOST.match(d))
        elif "#?#" in line or "#$#" in line:
            skipped += 1
        elif generic_too and line.startswith("##"):
            if usable(line[2:]):
                generic.append(line[2:])
            else:
                skipped += 1
        elif "##" in line:
            r = cosmetic(line)
            if r:
                hide.append(r)
            else:
                skipped += 1
        else:
            r = network(line)
            if r is None:
                skipped += 1
            else:
                (allow if r[0] else block).append(r[1])
    for sel in generic:
        trig = {"url-filter": ".*"}
        if excepted.get(sel):
            trig["unless-domain"] = sorted(set(excepted[sel]))
        hide.append({"trigger": trig, "action": {"type": "css-display-none", "selector": sel}})
    return block, hide, allow, skipped


def settle(path):
    """Waits until a file or folder is on the disk: after a power cut it would be there, but empty."""
    fd = os.open(path, os.O_RDONLY)
    try:
        os.fsync(fd)
    except OSError:
        pass                                # some file systems cannot do this for folders
    finally:
        os.close(fd)


def write(out, name, rules, allow):
    fresh = []
    try:
        for i in range(0, len(rules), SHARD):
            # ignore-previous-rules only works inside one list, so every shard
            # carries all the exceptions.
            fresh.append(os.path.join(out, "%s-%d.json" % (name, len(fresh))))
            with open(fresh[-1] + ".tmp", "w") as f:
                json.dump(rules[i:i + SHARD] + allow, f, separators=(",", ":"))
            settle(fresh[-1] + ".tmp")
    except BaseException:                   # a full disk: the old rules stay
        for path in fresh:
            if os.path.exists(path + ".tmp"):
                os.remove(path + ".tmp")
        raise
    for path in fresh:
        os.replace(path + ".tmp", path)
    settle(out)
    for f in os.listdir(out):
        if re.match(name + r"-\d+\.json$", f) and os.path.join(out, f) not in fresh:
            os.remove(os.path.join(out, f))
    return len(fresh)


def fetch(url, limit=30 * 1024 * 1024, seconds=3600):
    """The text at an address. ValueError if it is too long, incomplete, or does not end."""
    req = urllib.request.Request(url, headers={"User-Agent": "filter-updater"})
    data, end = bytearray(), time.monotonic() + seconds
    with urllib.request.urlopen(req, timeout=60) as answer:
        while True:
            piece = answer.read1(1 << 16)
            if not piece:
                if answer.length:       # reading in pieces does not complain by itself
                    raise ValueError("the connection ended early: " + url)
                return data.decode("utf-8", errors="replace")
            data += piece
            if len(data) > limit:
                raise ValueError("list is larger than 30 MB: " + url)
            if time.monotonic() > end:
                raise ValueError("the server is too slow: " + url)


def replace_file(path, text):
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        f.write(text)
    settle(path + ".tmp")
    os.replace(path + ".tmp", path)


def security(directory):
    """Writes one host name per line. A failed list keeps its old copy."""
    os.makedirs(directory, exist_ok=True)
    failed = 0
    for name, url in SECURITY.items():
        try:
            lines = fetch(url).splitlines()
            hosts = sorted({h for m in map(HOSTS_LINE.match, lines) if m for h in m[1].lower().split()} - LOCAL)
            if len(hosts) < 100:
                raise ValueError("suspiciously few hosts")
            updated = next((l.split(":", 1)[1].strip() for l in lines[:12]
                            if l.startswith("# Updated:")), "")
            replace_file(os.path.join(directory, name + ".hosts"), "\n".join(hosts) + "\n")
            replace_file(os.path.join(directory, name + ".date"), updated[:10] + "\n")
            print("%s: %d hosts" % (name, len(hosts)))
        except Exception as e:
            print("%s: not updated (%s)" % (name, e), file=sys.stderr)
            failed += 1
    return failed


def clean_rules(directory):
    """Writes clean.rules (the format is described in clean.h)."""
    try:
        providers = json.loads(fetch(CLEAN))["providers"]
        if len(providers) < 100:
            raise ValueError("suspiciously few providers")
        lines = []
        # the rules for every site first
        for name in sorted(providers, key=lambda n: n != "globalRules"):
            p = providers[name]
            groups = (("X", p.get("exceptions")),
                      ("Q", p.get("rules", []) + p.get("referralMarketing", [])),
                      ("W", p.get("rawRules")), ("D", p.get("redirections")))
            # providers that only block whole sites are the ad blocker's work
            if not any(values for kind, values in groups[1:]):
                continue
            lines.append("P\t" + p["urlPattern"])
            lines += ["%s\t%s" % (kind, v) for kind, values in groups for v in values or []
                      if "\n" not in v and "\t" not in v]
        os.makedirs(directory, exist_ok=True)
        replace_file(os.path.join(directory, "clean.rules"), "\n".join(lines) + "\n")
        print("address cleaning: %d rules" % len(lines))
        return True
    except Exception as e:
        print("address cleaning rules: not updated (%s)" % e, file=sys.stderr)
        return False


def custom(out, ident, source):
    if source.lower().startswith("http://"):
        sys.exit("use an https address: a list fetched over http could be altered on the way")
    if re.match(r"^https://", source):
        lines = fetch(source).splitlines()
    else:
        with open(os.path.expanduser(source), "rb") as f:
            data = f.read(30 * 1024 * 1024)
        wide = data[:2] in (b"\xff\xfe", b"\xfe\xff")         # as some editors on Windows save
        lines = data.decode("utf-16" if wide else "utf-8", errors="replace").splitlines()
    first = next((l.strip().lower() for l in lines if l.strip()), "")
    if first.startswith(("<!doctype", "<html", "<head", "<?xml")):
        sys.exit("that is a web page, not a block list")
    hosts, rest = [], []
    for line in lines:
        line = line.replace("\0", "").strip(" \t\ufeff")         # the engine refuses the whole list for one NUL
        m = HOSTS_LINE.match(line)
        if m:
            hosts += m[1].lower().split()
        elif re.match(r"^[a-z0-9-]+(\.[a-z0-9-]+)+$", line, re.I):   # a bare host name
            hosts.append(line.lower())
        elif line and not re.match(r"#+(\s|$)", line):       # "## Section" is a comment too
            rest.append(line)
    hosts = sorted({h for h in hosts if HOST.match(h)} - LOCAL)
    block, hide, allow, skipped = convert(rest + ["||%s^" % h for h in hosts], True)
    rules = hide + block
    if not rules:
        sys.exit("no usable rules in this list")
    if len(rules) + len(allow) > LIMIT:
        rules = rules[:LIMIT - len(allow)]
    os.makedirs(out, exist_ok=True)
    write(out, "custom-" + ident, rules, allow)
    # Addresses typed or clicked are checked against hosts-file entries as well.
    replace_file(os.path.join(out, "custom-%s.hosts" % ident), "".join(h + "\n" for h in hosts))
    replace_file(os.path.join(out, "custom-%s.count" % ident), "%d\n" % len(rules))
    print("custom list: %d rules, %d unsupported" % (len(rules), skipped))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", "--out", default=os.path.join(os.path.dirname(__file__), "..", "filters"))
    ap.add_argument("lists", nargs="*")
    ap.add_argument("--security", metavar="DIR")
    ap.add_argument("--security-only", action="store_true")
    ap.add_argument("--clean-only", metavar="DIR")
    ap.add_argument("--custom", nargs=2, metavar=("ID", "SOURCE"))
    args = ap.parse_args()

    if args.clean_only:
        sys.exit(0 if clean_rules(args.clean_only) else 1)
    if args.custom:
        if not re.match(r"^[a-z0-9]+$", args.custom[0]):
            sys.exit("bad list id")
        return custom(args.out, *args.custom)
    if args.security and security(args.security) and args.security_only:
        sys.exit(1)
    if args.security_only:
        return

    if args.lists:
        lines = []
        for f in args.lists:
            lines += open(f, encoding="utf-8").read().splitlines()
        annoy = None
    else:
        lines, annoy = download(LISTS), download(ANNOY)

    sets = [("ads", convert(lines, False))]
    if annoy:
        sets.append(("annoy", convert(annoy, True)))
    # Download and convert everything before touching the old files.
    if not args.lists and (len(sets[0][1][0]) < 1000 or len(sets[1][1][1]) < 1000):
        sys.exit("suspiciously few rules, keeping the old filters")

    os.makedirs(args.out, exist_ok=True)
    for name, (block, hide, allow, skipped) in sets:
        if name == "ads":
            hide.insert(0, {"trigger": {"url-filter": ".*"}, "action": {
                "type": "css-display-none", "selector": ", ".join(GENERIC_HIDE)}})
        n = write(args.out, name, hide + block, allow)
        print("%s: %d block, %d hide, %d allow, %d unsupported -> %d shards"
              % (name, len(block), len(hide), len(allow), skipped, n))
    if not args.lists:
        clean_rules(args.out)       # without it the older copy stays in use


if __name__ == "__main__":
    main()
