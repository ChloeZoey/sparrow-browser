#!/bin/bash
# Sparrow in broken surroundings: damaged files, full and read-only disks, processes that die or hang, being
# killed while it writes, odd systems and settings. All of it runs in cages (cage.sh), several Sparrows side
# by side in each. About 40 minutes, or one part:
#   tests/torture/broken.sh [files|disk|procs|kill|odd] [filter] [more]
#   BIN=~/.cache/sparrow-torture/asan/sparrow-asan MEM=2200M tests/torture/broken.sh files
# Results: ~/.cache/sparrow-torture/runs/broken-PART/result.txt, and pictures beside it. What to look for:
#   files  a line for each file and damage; "NOT SHOWN", "ended", "did not end", and "left:", how much of the
#          good content is still there afterwards (in the file itself or in a copy that was kept)
#   disk   "changed: nothing" while the disk is full; messages (pictures); nothing half made left behind
#   procs  "next page True" after every kill; nothing left running
#   kill   "faults none"; every step of an import "fine"
#   odd    "page True", "alive True"
. "$(dirname "${BASH_SOURCE[0]}")/cage.sh"
export TASKS=${TASKS:-3000} SEED=0
cc -O1 -shared -fPIC -o "$TT/broken-shim.so" "$T/broken-shim.c" -ldl || exit 1
for i in 1 2 3; do CAGE_BIND+=(--size 40000000 --tmpfs /tmp/small$i); done     # the disks that get full
export CAGE_ENV="SHIM=$TT/broken-shim.so${LANES:+ LANES=$LANES}"          # LANES=N: Sparrows side by side
part() { local p=$1; shift; cage 900 620 "broken-$p" "python3 $T/broken-$p.py $(printf "'%s' " "$@")"; }
case ${1:-all} in
    files) part files 0/1 "${2:-.}" "${3:-^(?!pipe)}" ;;       # a pipe in place of a file: hangs, known
    disk|procs|kill|odd) part "$1" "${2:-.}" ${3:+"$3"} ;;
    all) part files 0/1 . '^(?!pipe)' & part disk; wait; part procs & part kill; wait; part odd ;;
    *) sed -n '2,18p' "$0"; exit 1 ;;
esac
