#!/bin/bash
# Several aimed tests one after another in one cage: monkey-all.sh "print" "windows data" "clipboard" ...
# NORMAL=1 uses the ordinary build. Results also in ~/.cache/sparrow-torture/runs/monkey-all*/
[ "$NORMAL" ] && export BIN="$(dirname "$(dirname "$(dirname "$(readlink -f "$0")")")")/sparrow"
. "$(dirname "$0")/monkey-aim.sh"
f=$(mktemp); export AIM_COLLECT=$f
for t in "$@"; do set -- $t; bash "$(dirname "$0")/monkey-$1.sh" ${@:2}; done
unset AIM_COLLECT; aim all${NORMAL:+-normal} "$(cat "$f")"; rm -f "$f"
