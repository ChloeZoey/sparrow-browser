#!/bin/bash
# The browsing test at several sizes, two computers at a time: small-all.sh "SIZE:SWAP ..." [script]
# e.g. small-all.sh "1024:none 512:none 256:zram"      results in ~/.cache/sparrow-vm/SIZE-SWAP.txt
T=$(cd "$(dirname "$0")" && pwd); D=${VM_DIR:-$HOME/.cache/sparrow-vm}; F=${2:-$T/small-browse.sh}; export TAG
printf '%s\n' $1 | xargs -P ${JOBS:-2} -I{} bash -c 'IFS=: read m s <<< "{}"; n=$m-$s$TAG
    SWAP=$s CORES=${CORES:-2} LIMIT=${LIMIT:-1500} bash "$0" $m $n "$1" > "$2/$n.txt" 2>&1; echo "=== $n"; cat "$2/$n.txt"' "$T/small.sh" "$F" "$D"
