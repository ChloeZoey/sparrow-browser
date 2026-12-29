#!/bin/bash
# Graphics card tests. These open Sparrow windows on your REAL screen (a virtual one cannot
# use the card): do not cover them while it runs. Throwaway profiles only.
#   tests/gpu/run.sh check   one minute: do pages appear with the card on and off?
#   tests/gpu/run.sh bench   about 20 minutes: default, card, card with threads
#   tests/gpu/run.sh start   about 3 minutes: time of the first page after starting
set -e
G=$(cd "$(dirname "$0")" && pwd); PROJ=$(dirname "$(dirname "$G")")
[ -x "$PROJ/sparrow" ] || { echo "build first: see tests/README.md"; exit 1; }
RUNS="$HOME/.cache/sparrow-test-runs"; mkdir -p "$RUNS"; rm -rf "$RUNS"/gpu.*
W=$(mktemp -d "$RUNS/gpu.XXXXXX")
trap 'rm -rf "$W"/*prof "$W"/prof "$W"/store' EXIT
cp "$G"/*.py "$G"/*.sh "$G"/*.html "$W/"; mkdir "$W/store"
export DISPLAY="${DISPLAY:-:0.0}" SPARROW_PROJ="$PROJ"
case "$1" in
    check) bash "$W/verify.sh" "$W" ;;
    bench) NO_SHM_ENV=1 python3 -I "$W/bench2.py" "$W" "$PROJ/sparrow" "$W/results.json" && python3 -I "$W/report.py" "$W/results.json" ;;
    start) python3 -I "$W/cache2.py" "$W" ;;
    *) sed -n '2,7p' "$0"; exit 1 ;;
esac
echo "work folder: $W"
