#!/bin/bash
# Random and hostile input for every function that takes text from outside (see fuzz.c, fuzz.py).
#   fuzz.sh [SECONDS] [SEEDS] [TARGET...]     each target, each seed that long; two at a time
#   fuzz.sh big [TARGET...]                   1 MB inputs: how the time grows with the size
#   fuzz.sh again TARGET FILE...              these inputs once more
# "fuzz.sh list" names the targets; those starting with "py-" are the Python helpers.
# Everything runs in a cage. Results and the inputs that failed: runs/fuzz-*/ (see cage.sh).
cd "$(dirname "$0")" && . ./cage.sh
sleep() { command sleep 0.15; }          # look for a free place more often
O=$TT/fuzz; mkdir -p "$O"
PY="py-lists py-security py-clean py-exports py-browsers"
if [ ! -x "$O/fuzz-asan" ] || [ -n "$(find fuzz.c ../../*.c ../../*.h -newer "$O/fuzz-asan" | head -1)" ]; then
    echo "building"; (
    [ -f "$DEV/env.sh" ] && . "$DEV/env.sh"
    W="-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-unused-function -Wno-unused-variable -Wno-sign-compare -Wno-deprecated-declarations"
    F="$(pkg-config --cflags webkit2gtk-4.1)" L="$(pkg-config --libs webkit2gtk-4.1) -lm"
    gcc -g -O2 $W $F fuzz.c -o "$O/fuzz-fast" $L &&
    gcc -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fsanitize-recover=address,undefined \
        -fsanitize-coverage=trace-pc $W $F fuzz.c -o "$O/fuzz-asan" $L) || exit 1
fi
cat > "$O/one.sh" <<'IN'
# TARGET ARGUMENTS...: one process with a profile of its own, removed afterwards
t=$1; d=/tmp/h-$t-$$; shift; to=$P/$t.$1.txt; case $1 in big|one) ;; *) to=$P/$t.$2.txt ;; esac; mkdir -p $d/c $d/d $d/k $d/t $d/home $d/bin $P/out
printf '#!/bin/sh\ncat "$TMPDIR/fuzz-json"\n' > $d/bin/python3; chmod +x $d/bin/python3    # for "browsers"
export HOME=$d/home XDG_CONFIG_HOME=$d/c XDG_DATA_HOME=$d/d XDG_CACHE_HOME=$d/k TMPDIR=$d/t
case $t in
    py-*) timeout $(($1 + 600)) python3 -I $T/fuzz.py ${t#py-} "$1" "$2" $P/out $TT/fuzz/fuzz-fast ;;
    *)  [ $t = browsers ] && export PATH=$d/bin:$PATH
        if [ "$1" = big ]; then timeout 600 $TT/fuzz/fuzz-fast $t big
        elif [ "$1" = one ]; then $TT/fuzz/fuzz-asan $t "$@"
        else timeout $(($1 + 120)) $TT/fuzz/fuzz-asan $t "$1" "$2" $P/out; fi ;;
esac > $to 2>&1
e=$?; [ $e -gt 1 ] && echo "$t $*: ended with code $e"; rm -rf $d; exit 0
IN
all="$("$O/fuzz-asan" list | cut -d' ' -f1)"
case $1 in
list) echo $all $PY; exit ;;
again) t=$2; shift 2; rm -rf "$O/again"; mkdir -p "$O/again"; cp -- "$@" "$O/again/"
    SEED=0 cage 800 600 fuzz-again "bash \$TT/fuzz/one.sh $t one \$TT/fuzz/again/*; cat \$P/$t.*.txt"; exit ;;
big) shift; name=fuzz-big; jobs=$(for t in ${*:-$all}; do [ $t = typed ] || echo "$t big"; done) ;;
*)  secs=${1:-60}; seeds=${2:-1 2 3}; shift; shift; name=fuzz-run
    jobs=$(for s in $seeds; do for t in ${*:-$all $PY}; do echo "$t $secs $s"; done; done) ;;
esac
printf '%s\n' "$jobs" > "$O/jobs"
MEM=${MEM:-2500M} SEED=0 cage 800 600 $name 'xargs -P2 -L1 bash $TT/fuzz/one.sh < $TT/fuzz/jobs'
cd "$TT/runs/$name" || exit 1
grep -h '^FAIL\|^SLOW\|^     ' ./*.txt | cut -c1-300 | awk '/^(FAIL|SLOW)/{k=$2$3$4; show=!seen[k]++} show' | head -${LINES_SHOWN:-150}
echo; grep -h ' inputs\|times: \| slowest took' ./*.txt | cut -c1-200
cat ./asan* ./ubsan* 2>/dev/null | grep -E 'ERROR: Address|runtime error|^    #[0-3] .*sparrow' | awk '!s[$0]++' | head -40
[ -z "$(ls asan* ubsan* 2>/dev/null)" ] && ! grep -q '^FAIL' ./*.txt
