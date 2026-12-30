#!/bin/bash
# tools/update-sparrow.py against a pretend GitHub (site.py): right and wrong answers, damaged and forged files. The part
# for root runs in a user namespace where /usr/local and /var/tmp are work folders: nothing real is touched.
#   tests/update/helper.sh        (needs a zip made by release/make-zip.py)
T=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$(dirname "$T")")
RUNS="$HOME/.cache/sparrow-test-runs"; mkdir -p "$RUNS"; W=$(mktemp -d "$RUNS/update.XXXXXX")
python3 -I - "$(ls -t "$PROJ"/release/sparrow-test-*.zip | head -1)" "$W/new.zip" <<'P'
import re, sys, zipfile                 # the newest zip, as if it were version 9.8.7
with zipfile.ZipFile(sys.argv[1]) as a, zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED) as b:
    for i in a.infolist():
        d = a.read(i)
        if i.filename == "sparrow/sparrow.c": d = re.sub(rb'(?m)^(#define SPARROW_VERSION ").*"', rb'\g<1>9.8.7"', d)
        b.writestr(i, d)
P
PORT=${PORT:-8771}; python3 -I "$T/site.py" $PORT "$W/new.zip" 9.8.7 > "$W/site.log" 2>&1 & SITE=$!
trap 'kill $SITE; rm -rf "$W"' EXIT; sleep 1
export SPARROW_UPDATE_SITE=http://127.0.0.1:$PORT
tool() { python3 -I "$PROJ/tools/update-sparrow.py" "$@" 2>&1 | sed "s#$W#W#g" | cut -c1-120 | tail -1; }
echo "== asking"
for k in good strange unfinished draft limit nonsense object endless; do echo $k > "$W/kind"; echo "$k: $(tool check)"; done
echo "== downloading"
for k in good damaged cut gone no-checksum other-version outside absolute link elsewhere no-installer not-a-zip; do
    echo $k > "$W/kind"; rm -rf "$W/f"; echo "$k: $(tool fetch 9.8.7 "$W/f" | sed 's/^[0-9a-f]\{64\}/SHA/') | left there: $(ls "$W/f" 2>/dev/null | wc -l)"; done
echo "a version that is not one: $(tool fetch '9;id' "$W/f")"
echo "== installing, as root of a namespace"
echo good > "$W/kind"; out=$(python3 -I "$PROJ/tools/update-sparrow.py" fetch 9.8.7 "$W/f"); sha=${out%% *}; zip=${out#* }
mkdir -p "$W/local/share/sparrow" "$W/local/sbin" "$W/vartmp"; cp "$PROJ/tools/update-sparrow.py" "$W/local/share/sparrow/"
printf '#!/bin/sh\necho "apt-get $*" >> /var/tmp/apt.log\n' > "$W/local/sbin/apt-get"; chmod +x "$W/local/sbin/apt-get"
root() { bwrap --ro-bind / / --dev /dev --proc /proc --bind "$W" "$W" --bind "$W/local" /usr/local --bind "$W/vartmp" /var/tmp \
    --unshare-user --uid ${AS:-0} --unshare-net --die-with-parent python3 -I /usr/local/share/sparrow/update-sparrow.py "$@" > "$W/root.log" 2>&1
    echo "exit $? | $(tail -1 "$W/root.log" | sed "s#$W#W#g" | cut -c1-110) | version there: $(cat "$W/local/share/sparrow/version" 2>/dev/null) | left in /var/tmp: $(ls "$W/vartmp" | grep -c update)"; }
echo "not as root: $(AS=1000 root install "$zip" $sha)"
echo "wrong checksum: $(root install "$zip" $(echo x | sha256sum | cut -c1-64))"
ln -s "$zip" "$W/f/link.zip"; echo "a link instead of the file: $(root install "$W/f/link.zip" $sha)"
mkfifo "$W/f/pipe"; echo "a pipe instead of the file: $(root install "$W/f/pipe" $sha)"
cp "$zip" "$W/f/changed.zip"; printf x >> "$W/f/changed.zip"; echo "changed after the check: $(root install "$W/f/changed.zip" $sha)"
echo "newer than what is there: $(root install "$zip" $sha)"
cmp <(unzip -p "$zip" sparrow/sparrow) "$W/local/bin/sparrow-bin" && echo "the program is the one in the zip | $(ls "$W/local/share/sparrow" | tr '\n' ' ')"
sort -u "$W/vartmp/apt.log" | cut -c1-90
echo "once more: $(root install "$zip" $sha)"
echo 10.0 > "$W/local/share/sparrow/version"; echo "an older one: $(root install "$zip" $sha)"
printf '#!/bin/sh\nexit 1\n' > "$W/local/sbin/apt-get"; echo 0.1.5 > "$W/local/share/sparrow/version"; echo "packages fail: $(root install "$zip" $sha)"
echo "files outside: $(ls /tmp/evil "$W/evil" 2>/dev/null | wc -l)"
