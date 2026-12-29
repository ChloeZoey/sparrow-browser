#!/bin/bash
# usage: check.sh URL -> code, final url, bytes, scripts, title
u="$1"
UA='Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15'
f=$(mktemp)
out=$(curl -s -m 25 -L --max-redirs 6 -A "$UA" -H 'Accept: text/html,*/*' -o "$f" -w '%{http_code}\t%{url_effective}\t%{size_download}' "$u" 2>/dev/null) || out="000\t-\t0"
sc=$(grep -oi '<script' "$f" | wc -l); ti=$(grep -oiP '(?<=<title>)[^<]{0,60}' "$f" | head -1 | tr '\t\n' '  ')
echo -e "$u\t$out\t$sc\t$ti"; rm -f "$f"
