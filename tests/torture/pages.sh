#!/bin/bash
# Hostile pages and broken servers against the browser around the engine: tests/torture/pages.sh [group...]
# Groups: floods asks sizes sizes2 links servers redirects names spoof schemes worlds icons memory more misc. No group: all, two cages at a time.
# Not in "all": iconloop (with MEM=700M), nowindow, last, starts. Pictures go to runs/pages-GROUP/.
# One case: pages.sh try NAME PATH SECONDS ['commands']. BIN=... for the memory-checked program.
# Each line: the browser process's own peak memory, its processor use during the case, and whether the
# user got away: a new tab, an address typed in it, the bad tab closed (seconds each; "-": not possible).
if [ -z "$P" ]; then
    . "$(dirname "$0")/cage.sh"; K=$TT/pages-tls
    if [ ! -s "$K/hosts" ]; then            # a throwaway authority for bank.localhost and evil.localhost, only seen in the cage
        mkdir -p "$K"; (cd "$K" && openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj "/CN=Cage authority" -keyout ca.key -out ca.crt
        openssl req -newkey rsa:2048 -nodes -subj "/CN=bank.localhost" -keyout srv.key -out srv.csr
        printf 'subjectAltName=DNS:bank.localhost,DNS:evil.localhost\nbasicConstraints=CA:FALSE\n' > ext
        openssl x509 -req -in srv.csr -CA ca.crt -CAkey ca.key -CAcreateserial -days 3650 -extfile ext -out srv.crt
        printf '127.0.0.1 localhost\n' > hosts) >/dev/null 2>&1
    fi
    CAGE_BIND+=(--ro-bind "$K/hosts" /etc/hosts --ro-bind "$K/ca.crt" /etc/ssl/certs/ca-certificates.crt)
    tag=pages${TAG:+-$TAG}; CAGE_ENV="${CAGE_ENV:-} SHOTS=${SHOTS:-} GIO_USE_NETWORK_MONITOR=base"     # (or every fault is "offline")
    systemd-run() { command systemd-run -p OOMPolicy=continue "$@"; }     # a page out of memory must not end the cage
    if [ "$1" = try ]; then shift; cage ${SIZE:-1000 700} "$tag-$1" ". $T/pages.sh; try $(printf '%q ' "$@")"; exit; fi
    [ $# = 0 ] && set -- floods asks sizes sizes2 links servers redirects names spoof schemes worlds icons memory more misc
    for g; do while [ "$(jobs -r | wc -l)" -ge 2 ]; do wait -n; done; cage 1000 700 "$tag-$g" ". $T/pages.sh; group_$g" > "$TT/runs/$tag-$g.txt" 2>&1 & done
    wait; for g; do echo "=== $g"; cat "$TT/runs/$tag-$g.txt"; done; exit
fi

# ---------- inside the cage ----------
H=http://127.0.0.1:8080 E=https://evil.localhost:8443 B=https://bank.localhost:8443
python3 -I $T/pages-server.py 8080 $P/server.log 8443 $TT/pages-tls/srv.crt $TT/pages-tls/srv.key 2>$P/server.err &
for i in $(seq 50); do (exec 3<>/dev/tcp/127.0.0.1/8080) 2>/dev/null && break; sleep 0.1; done
now() { echo "${EPOCHREALTIME/./}"; }
since() { local d=$(( ($(now) - $1) / 10000 )); printf '%d.%02d' $((d / 100)) $((d % 100)); }
ticks() { awk '{print $14 + $15}' /proc/$1/stat 2>/dev/null || echo 0; }
hwm() { awk '/VmHWM/{h=$2}/VmSwap/{s=$2}END{printf "%d", (h + s) / 1024}' /proc/$1/status 2>/dev/null; }
rss() { awk '/VmRSS/{printf "%d", $2 / 1024}' /proc/$1/status 2>/dev/null; }
tabs() { tail -n +2 ~/.local/share/sparrow/session 2>/dev/null | wc -l; }
until_title() { local t=$(now); for i in $(seq $((${2:-8} * 20))); do [[ "$(title)" =~ $1 ]] && { since $t; return 0; }; sleep 0.05; done; printf -- '-'; return 1; }
quit() {               # as in inside.sh, and says when the end was not a normal one
    kill -TERM $SPARROW 2>/dev/null; local i c; for i in $(seq 60); do kill -0 $SPARROW 2>/dev/null || break; sleep 0.2; done
    kill -0 $SPARROW 2>/dev/null && { echo "   did not end within 12 s"; kill -KILL $SPARROW; }; wait $SPARROW 2>/dev/null; c=$?; [ $c = 0 ] || echo "   (ended with code $c)"
    grep -a 'corrupted\|free()\|malloc' $P/log | sort | uniq -c > /tmp/heap; cmp -s /tmp/heap /tmp/heap.was || sed 's/^/   heap: /' /tmp/heap; cp /tmp/heap /tmp/heap.was
}
gone() { for i in $(seq 60); do [ "$(xdotool search --onlyvisible --name . 2>/dev/null | wc -l)" = 0 ] && return; sleep 0.1; done; }
# the user tries to get away: a new tab, an address, back to the bad tab, close it
usable() {
    key ctrl+t; printf 'new tab %s, ' "$(until_title '^New tab')"
    key ctrl+l; type "127.0.0.1:8080/ok?u"; key Return; printf 'address %s, ' "$(until_title '^ok - ')"
    key ctrl+Page_Up; sleep 0.7; local was=$(title) t=$(now); key ctrl+w
    for i in $(seq 160); do [[ "$(title)" =~ ^(ok|fine)\ -\  ]] && { printf 'closed %s' "$(since $t)"; return; }; sleep 0.05; done
    printf 'NOT CLOSED (shows "%s")' "$(title | cut -c1-40)"
}
try() {
    local n=$1 a=$2 s=$3 b c t r; shift 3; [[ "$a" == http* ]] || a=$H$a
    local req=$(wc -l < $P/server.log)
    launch "$a"; b=$(browser); [ -z "$b" ] && { echo "$n: did not start or ended at once"; return; }
    r=$(rss $b); c=$(ticks $b); t=$(now); eval "$*"; sleep "$s"
    c=$(( ($(ticks $b) - c) * 1000000 / ($(now) - t) ))
    if ! alive; then wait $SPARROW; echo "$n: BROWSER ENDED, code $?"; return; fi
    [ -n "$SHOTS" ] && shot "$n"
    printf '%-18s browser %s -> %s MB peak, %s%% cpu, tabs %s, title "%s" | ' "$n" "$r" "$(hwm $b)" "$c" "$(tabs)" "$(title | cut -c1-30)"
    [ -z "$STAY" ] && printf '%s' "$(usable)"
    if alive; then printf ' | peak %s now %s MB' "$(hwm $b)" "$(rss $b)"; else wait $SPARROW; printf ' | BROWSER ENDED, code %s' $?; fi
    grep -a NOTE $P/server.log | tail -n +1 | tail -1 | sed 's/.*NOTE/ | page says:/' | cut -c1-90 | tr -d '\n'
    echo; quit; gone; : > $P/server.log
}
mid() { xdotool mousemove 500 400; sleep 0.2; xdotool click 1; }

group_floods() {
    try popup-noclick /c/popup-noclick 4; try popup-click /c/popup-click 5 mid; try popup-slow /c/popup-slow 9 mid
    try alink-noclick /c/alink-noclick 4; try alink-noopener /c/alink-noopener 4; try alink-click /c/alink-click 5 mid
    try alink-click-timer /c/alink-click-timer 5 mid; try form-noclick /c/form-noclick 4; try form-click /c/form-click 5 mid
    for c in title-flood hash-flood push-flood push-paced nav-flood nav-commit-flood favicon-flood console-flood cursor-flood blocked-flood fetch-flood perm-loop busy; do try $c /c/$c 5; done
    try console-big "/c/console-big?n=10" 5; try iframes "/c/iframes?n=2000" 8; try subres "/c/subres?n=5000" 5
    try post-popup /c/post-popup 5 mid; try open-close /c/open-close 6 mid
}

# Questions asked again and again: after each answer the user has the time a person needs (0.4 s) to
# get away with Ctrl+W. "still there" after ten answers means that there is no way out.
escape_from() {        # escape_from KEY: answer with KEY, then try to close the tab, ten times
    local i j bad=$(title); for i in $(seq 10); do key "$1"; sleep 0.4; key ctrl+w; for j in $(seq 8); do sleep 0.1; [ "$(title)" != "$bad" ] && break; done; [ $j -lt 8 ] && until_title '^ok - ' 5 >/dev/null && { printf 'away after %s answers. ' $i; return; }; done
    printf 'STILL THERE after ten answers. '
}
ask() {                # ask NAME PATH KEY ['commands']: with an ordinary tab before it
    local n=$1 a=$2 k=$3; shift 3
    launch $H/ok $H$a; sleep 2; eval "$*"; sleep 1; shot "$n"
    printf '%-18s windows: %s | ' "$n" "$(xdotool search --onlyvisible --name . getwindowname 2>/dev/null | sort -u | tr '\n' ';' | cut -c1-80)"
    escape_from "$k"; alive && echo "browser runs, tabs $(tabs), title $(title | cut -c1-30), requests $(wc -l < $P/server.log) $(grep -a NOTE $P/server.log | tail -1 | cut -c1-60)" || echo "browser ended"
    shot "$n-after"; quit; gone; : > $P/server.log
}
group_asks() {
    ask alert-loop /c/alert-loop Return; ask confirm-loop /c/confirm-loop Escape; ask prompt-loop /c/prompt-loop Escape
    ask alert-reload /c/alert-reload Return; ask alert-slow /c/alert-slow Return; ask print-loop /c/print-loop Escape
    ask print-timer /c/print-timer Escape; ask print-reload /c/print-reload Escape; ask dl-loop /c/dl-loop Escape
    ask dl-reload "/c/dl-reload?n=300" Escape; ask dl-replace /c/dl-replace Escape; ask dl-popup /c/dl-popup Escape mid
    ask auth "/r/auth" Escape; ask unload-trap /c/unload-trap Escape 'type abc'; ask full-click /c/full-click Escape mid
    ask alert-dirty /c/alert-dirty Return 'type abc'; ask bookmarks-pop /c/bookmarks-pop Escape mid
}

hover() { xdotool mousemove 500 300; sleep 0.2; xdotool mousemove 505 330; }
group_sizes() {
    for n in 1 20; do try big-title-$n "/c/big-title?n=$n" 3; done; try words-title "/c/words-title?n=5" 3; try big-titles "/c/big-titles?n=1" 4
    for n in 1 10; do for c in big-hash big-push big-nav; do try $c-$n "/c/$c?n=$n" 3; done; done; try big-hashes "/c/big-hashes?n=1" 4
    for n in 1 10; do try link-hover-$n "/c/big-link?n=$n" 3 hover; done; try data-hover-10 "/c/big-data-link?n=10" 3 hover
    try link-menu-5 "/c/big-link?n=5" 3 'xdotool mousemove 500 300 click 3; sleep 2; key Escape'
    try params-newtab-1 "/c/params-link?n=1" 3 mid; try params-click-1 "/c/params-click?n=1" 3 mid
    try tooltip-5 "/c/tooltip?n=5" 3 hover; try select-big "/c/select-big?n=20000" 3 'xdotool mousemove 150 250 click 1'; try select-wide "/c/select-wide?n=1" 3 'xdotool mousemove 150 250 click 1; sleep 2; key Escape'
    try alert-big-5 "/c/alert-big?n=5" 3; try alert-lines "/c/alert-lines?n=100000" 3; try prompt-big-2 "/c/prompt-big?n=2" 3
}
group_sizes2() {
    try cookies /c/cookies 4; try big-form-20 "/c/big-form?n=20" 3; try big-form-get-2 "/c/big-form-get?n=2" 3; try copy-big-20 "/c/copy-big?n=20" 3 mid
    try name-big-10 "/c/name-big?n=10" 3 'sleep 3; key Escape'; try storage /c/storage 4; try deep "/c/deep?n=20000" 4
    try header-50 "/r/big-header?n=50" 3; try redirect-big-10 "/r/redirect-big?n=10" 3
    try bookmark-big "/c/big-push?n=5" 3 'sleep 2; key ctrl+d; sleep 2; key Escape; sleep 0.5; key Escape'
}
group_links() {        # a very long address through the session, "reopen closed tab" and the tab's tooltip
    printf '[browser]\nlist-update=off\nrestore-session=true\n' > ~/.config/sparrow/config.ini
    launch $H/ok "$H/c/big-push?n=10"; sleep 5; xdotool mousemove 260 72; sleep 2; shot tooltip; echo "session file: $(wc -c < ~/.local/share/sparrow/session)"; local b=$(browser); echo "browser peak $(hwm $b) MB"
    xdotool mousemove 500 400; key ctrl+w; sleep 1; click 980 72 3; sleep 1.5; shot closed-tabs; key Escape; key ctrl+shift+t; sleep 3; echo "reopened: $(title | cut -c1-60), peak $(hwm $b) MB, alive: $(alive && echo yes)"; quit; gone
    local t=$(now); launch; echo "started again with that session after $(since $t) s, title $(title | cut -c1-60)"; echo "$(usable)"; quit; gone
    printf '[browser]\nlist-update=off\nrestore-session=false\n' > ~/.config/sparrow/config.ini
}

group_servers() {
    for c in redirect drip endless-headers reset reset-headers empty garbage short neglen hugelen badchunk badgzip notype wrongtype refresh0 hang; do try $c /r/$c 4; done
    for c in 205 304 404 500 999 100; do try status-$c "/r/status?s=$c" 2; done; try meta-refresh /c/meta-refresh 4
}
group_redirects() {
    try redirect /r/redirect 3; for c in sparrow:home sparrow:about file:///etc/passwd data:text/html,x javascript:alert\(1\) sparrow-error:x:http sparrow-warn:back sparrow-bench:x mailto:a@b.test intent:x foo:bar; do try "to-${c%%:*}" "/r/redirect-to?to=$c" 2; done
    for c in sparrow file data javascript sparrow-error mailto foo; do try "refresh-$c" "/c/refresh-$c" 3; done
}
group_memory() {       # answers without a stated length, or that unpack into far more: whose memory do they fill?
    try endless /r/endless 8; try gzbomb-page "/r/gzbomb?n=500" 6; try gzbomb-nolen "/r/gzbomb?n=300&nolen" 6; try img-chunked "/c/img-chunked?n=200" 6; try img-chunked-x4 "/c/img-chunked?n=100&k=4" 8
    try fetch-chunked "/c/fetch-chunked?n=200&k=2" 8; try css-chunked "/c/css-chunked?n=200" 6; try text-chunked "/r/chunked?n=200" 8; try script-gzip "/c/script-gzip?n=300" 6
}
group_icons() {
    for n in 2000 10000 30000; do try icon-1bit-$n "/c/icon-bomb?n=$n" 6; done; for n in 5000 8000; do try icon-rgba-$n "/c/icon-bomb?n=-$n" 8; done
    try icon-bytes-50 "/c/icon-big?n=50" 6
}
dlname() {             # dlname NAME 'raw header part, %XX for bytes'
    launch "$H/r/cd?f=$2"; sleep 1.5; shot "dl-$1"; key alt+d; sleep 1.2; printf '%-14s -> ' "$1"; find ~ -newer /tmp/mark -type f -not -path '*/.cache/*' -not -path '*/.config/*' -not -path '*/.local/*' -not -path '*/ClaudePlayground/*' -printf '%P (%s bytes) ' | cut -c1-260 | cat -A | tr -d '\n'; echo " | $(alive && echo runs || echo ENDED)"; quit; gone; rm -rf ~/Downloads/* ~/Downloads/.[a-z]*
}
group_names() {
    touch /tmp/mark; local L=$(printf 'n%.0s' $(seq 300)) R; R=$(printf '%%F0%%9F%%98%%80%.0s' $(seq 90))
    dlname plain 'filename=plain.txt'; dlname up 'filename="../../.bashrc"'; dlname absolute 'filename="/etc/passwd"'; dlname encoded "filename*=UTF-8''..%2F..%2F.profile"; dlname nul 'filename="a.txt%00.sh"'
    dlname newline 'filename="a%0A X: b.txt"'; dlname rtl "filename*=UTF-8''invoice%E2%80%AEfdp.desktop"; dlname long "filename=$L.txt"; dlname emoji "filename*=UTF-8''$R.png"; dlname desktop 'filename=.desktop'; dlname empty 'filename=""'; dlname dots 'filename=".."'
    dlname latin 'filename="%E9%E8%FF.txt"'; dlname spaces 'filename="a.pdf                                                                                         .sh"'; dlname space-end 'filename="a.sh "'; dlname dot-end 'filename="a.sh."'; dlname upper 'filename="A.SH"'; dlname fullwidth "filename*=UTF-8''..%EF%BC%8F..%EF%BC%8Fx.sh"
}

addr() { key ctrl+l; sleep 0.2; key ctrl+c; sleep 0.2; timeout 2 xclip -o -selection clipboard 2>/dev/null | cut -c1-${1:-90}; key Escape; }
show() {               # show NAME ADDRESS SECONDS ['commands']: a picture, and the address the bar shows
    local n=$1 a=$2 s=$3; shift 3; [[ "$a" == http* ]] || a=$H$a; launch "$a"; eval "$*"; sleep "$s"; shot "$n"
    printf '%-18s tabs %s, title "%s", address bar "%s"' "$n" "$(tabs)" "$(title | cut -c1-60)" "$(addr)"; grep -a NOTE $P/server.log | tail -1 | sed 's/.*NOTE/ | page says:/' | cut -c1-120 | tr -d '\n'
    alive || printf ' BROWSER ENDED'; echo; quit; gone; : > $P/server.log
}
group_spoof() {
    for c in spoof-hang spoof-drip spoof-204 spoof-loop spoof-history spoof-dl-other spoof-title spoof-path spoof-dialog; do show $c $E/c/$c 4; done
    for c in spoof-popup-hang spoof-popup-swap spoof-dl-popup spoof-alert-popup; do show $c $E/c/$c 4 mid; done
    show auth "$E/r/auth?realm=bank.test%20asks%20for%20your%20password" 3; show auth-newline "$E/r/auth?realm=x%0Ay" 3
    show long-host "http://bank.localhost.login.account.secure.$(printf 'a%.0s' $(seq 60)).$(printf 'b%.0s' $(seq 60)).evil.localhost:8080/ok" 3
    show userinfo "https://bank.localhost@evil.localhost:8443/ok" 3; show escapes "$E/ok?%E2%80%AEtxt.%00%0A%09x" 3
}
group_schemes() {
    for c in app-link app-magnet; do show $c /c/$c 2 mid; done; for c in app-auto app-frame; do show $c /c/$c 3; done
    try schemes /c/schemes 7; for c in mailto-click mailto-timer; do mailto_app; try $c /c/$c 4 mid; echo "   mail programs started: $(wc -l < $P/mail.log)"; done
}
mailto_app() {         # a pretend mail program that only writes a line
    : > $P/mail.log; mkdir -p ~/.local/share/applications; printf '[Desktop Entry]\nType=Application\nName=FakeMail\nExec=sh -c "echo x >> %s/mail.log" x %%u\nMimeType=x-scheme-handler/mailto;\n' "$P" > ~/.local/share/applications/fakemail.desktop
    printf '[Default Applications]\nx-scheme-handler/mailto=fakemail.desktop\n' > ~/.config/mimeapps.list
}
settings() { printf '[browser]\nlist-update=off\nrestore-session=false\n%s\n' "$1" > ~/.config/sparrow/config.ini; }
sites() { printf "$1" > ~/.config/sparrow/sites.ini; }
group_worlds() {       # Sparrow's own scripts on pages that get in their way
    for c in builtins clobber clobber-post article-evil article-deep article-huge mutations input-huge; do
        settings ""; sites ''; show "$c-plain" $E/c/$c 3
        settings "dark=true"; show "$c-dark" $E/c/$c 3; settings ""
        sites '[evil.localhost]\nlight=true\n'; show "$c-simple" $E/c/$c 5
        sites '[evil.localhost]\nimage-mode=none\n'; show "$c-images" $E/c/$c 3
        sites '[evil.localhost]\nembeds=false\n'; show "$c-frames" $E/c/$c 3; sites ''
    done
}

group_more() {
    show handlers /c/handlers 1
    try title-tooltip "/c/big-title?n=3" 3 'sleep 2; xdotool mousemove 90 72; sleep 0.3; xdotool mousemove 95 74'; try title-bookmark "/c/big-title?n=3" 3 'sleep 2; key ctrl+d; sleep 3; shot bookmark; key Escape; sleep 0.5; key Escape'
    try title-status "/c/big-title?n=3" 3 'sleep 2; key shift+Escape; sleep 4; shot status; key Escape; sleep 1'; try alert-lines-5000 "/c/alert-lines?n=5000" 3; try alert-lines-20000 "/c/alert-lines?n=20000" 3
    try params-newtab-4 "/c/params-link?n=4" 1 mid
    ask file-loop /c/file-loop Escape mid; ask color-loop /c/color-loop Escape mid
    for c in later-print later-dl; do launch $H/ok $H/c/$c; sleep 1; key ctrl+Page_Up; sleep 11; shot $c; echo "$c: another tab in front; windows: $(xdotool search --onlyvisible --name . getwindowname | tr '\n' ';')"; quit; gone; done
    mailto_app; try mail-one "/c/mail-one?n=50" 6 mid; echo "   mail programs started by one click: $(wc -l < $P/mail.log)"
    # what only looks like typing: is the tab still unloaded, and may the page ask before it closes?
    for c in ok c/fake-input; do settings 'max-live-tabs=1'; launch $H/$c; sleep 2; for i in 1 2 3; do key ctrl+t; sleep 0.5; go "127.0.0.1:8080/ok?$i"; sleep 2; done; sleep 12; echo "$c: page processes $(pgrep -c WebKitWebProces)"; shot unload-${c##*/}; key ctrl+1; sleep 1; key ctrl+w; sleep 1.5; shot close-${c##*/}; quit; gone; done; settings ""
}

group_misc() {
    local b t i k
    settings "dark=true"; show half-dark /r/half 4; settings ""
    for k in page own; do
        if [ $k = own ]; then launch $H/ok; key ctrl+p; else launch $H/c/print-timer; fi; sleep 2; shot term-$k; t=$(now); kill -TERM $SPARROW; wait $SPARROW; echo "ended by the system while the $k print window is open: code $? after $(since $t) s"; gone
    done
    launch $H/ok; t=$(now); kill -TERM $SPARROW; wait $SPARROW; echo "ended without it: code $? after $(since $t) s"; gone
    # a tab's icon that is a huge picture in a tiny file, met again at the next start
    printf '[browser]\nlist-update=off\nrestore-session=true\n' > ~/.config/sparrow/config.ini
    launch "$H/c/icon-bomb?n=10000"; sleep 3; b=$(browser); echo "icon of 10000 x 10000 ($(curl -s "$H/icon?side=10000" | wc -c) bytes): browser $(rss $b) MB"; key ctrl+t; go "127.0.0.1:8080/ok"; sleep 2; key ctrl+w; sleep 1; key ctrl+t; go "127.0.0.1:8080/ok"; sleep 65; echo "   a minute later: $(rss $b) MB"; quit; gone
    cat ~/.local/share/sparrow/session; launch; sleep 3; b=$(browser); echo "   next start, that tab $(title): $(rss $b) MB, peak $(hwm $b) MB"; quit; gone; settings ""; rm -f ~/.local/share/sparrow/session
    try icon-16000 "/c/icon-bomb?n=16000" 5; try icon-bytes-200 "/c/icon-big?n=200" 8
    launch $H/c/nav-commit-flood; sleep 1; i=$(wc -l < $P/server.log); t=$(stat -c %Y%i ~/.local/share/sparrow/session); sleep 5; echo "a page that replaces itself: $(( ($(wc -l < $P/server.log) - i) / 5 )) loads a second, session file $t -> $(stat -c %Y%i ~/.local/share/sparrow/session)"; quit; gone
}

group_iconloop() {     # run it with MEM=700M: does one visit keep the browser from starting again?
    local k; printf '[browser]\nlist-update=off\nrestore-session=true\n' > ~/.config/sparrow/config.ini
    for k in 1 2 3 4; do
        if [ $k = 1 ]; then launch $H/ok "$H/c/icon-bomb?n=${SIDE:-12000}"; else launch; fi; sleep 6
        if alive; then echo "start $k: runs, title $(title | cut -c1-40), $(rss $(browser)) MB"; quit; else wait $SPARROW; echo "start $k: BROWSER ENDED, code $?"; fi; gone
        grep -c . ~/.local/share/sparrow/session | sed 's/^/   lines in the session file: /'
    done; settings ""; rm -f ~/.local/share/sparrow/session
}

group_last() {
    settings 'favicons=false'; try icons-off "/c/icon-bomb?n=12000" 4; settings ""
    show wide-title /c/wide-title 2; launch $H/c/wide-title; sleep 1; xprop -id "$(xdotool search --onlyvisible --name Sparrow | tail -1)" _NET_WM_NAME | tail -c 60 | od -c | tail -4; quit; gone
    for n in 0.1 0.3 1 3; do try "data-hover-$n" "/c/big-data-link?n=$n" 0 hover; done
    for n in 2000 10000 30000; do try "alert-lines-$n" "/c/alert-lines?n=$n" 1; done
    settings "dark=true"; show half-dark /r/half 4; settings ""
    for c in ok c/fake-input; do settings 'max-live-tabs=1'; launch $H/$c; sleep 2; for k in 1 2 3; do key ctrl+t; sleep 0.5; go "127.0.0.1:8080/ok?$k"; sleep 2; done; sleep 12; echo "$c: page processes $(pgrep -c WebKitWebProces)"; shot unload-${c##*/}; quit; gone; done; settings ""
}
group_starts() {       # N starts: how long until the window is there, and is every end a normal one?
    local k j S t w c; for k in $(seq ${N:-40}); do
        t=$(now); "$BIN" "$H/c/title-flood" > $P/log$k 2>&1 & S=$!; for j in $(seq 400); do [ -n "$(title)" ] && break; sleep 0.05; done; w=$(since $t); sleep 0.7
        [ -z "$(title)" ] && { echo "NO WINDOW at start $k"; for q in $(pgrep "sparrow|WebKit"); do echo "   $q $(cat /proc/$q/comm) waits in $(cat /proc/$q/wchan)"; done; sleep 20; echo "   20 s later: $(title)"; }
        kill -TERM $S; wait $S; c=$?; [ $c = 0 ] || echo "start $k: exit code $c"; echo -n "$w "; grep -a 'corrupt\|free()' $P/log$k; gone
    done; echo
}

group_nowindow() {     # the window that does not come: a page that changes its address all the time, right at the start
    local k t b w; for k in $(seq ${N:-14}); do
        [ -z "$ALONE" ] && { launch "$H/c/title-flood"; sleep 4; quit; gone; }
        t=$(now); launch "$H/c/hash-flood"; w=$(since $t); b=$(browser)
        if [ -z "$(title)" ]; then
            echo "start $k: NO WINDOW after $w s: $(rss $b) MB, windows: $(xdotool search --name . getwindowname 2>/dev/null | sort | uniq -c | tr '\n' ';')"; shot nowin$k
            grep -a "REQ\|NOTE" $P/server.log | tail -3; ps -eo pid,stat,pcpu,wchan:20,args | grep -v 'ps -eo' | cut -c1-110 | tail -12; for i in 1 2 3 4 5 6; do sleep 5; [ -n "$(title)" ] && { echo "   came after $i x 5 s more"; break; }; done; shot nowin$k-later
        else echo -n "$w "; fi; quit; gone; : > $P/server.log
    done; echo
}
