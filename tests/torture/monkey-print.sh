#!/bin/bash
# GTK's print dialog: click "Print to File", type letters that no printer's name has (GTK's search in the
# list then takes the choice back), change "Pages per side" on the second page: that ended the whole browser
# before 0.1.5, which greys that page out while no printer is chosen.
. "$(dirname "$0")/monkey-aim.sh"
aim print '
setup() { shot "$1-list"; at Print 140 28; shot "$1-setup"; at Print 208 140; sleep .4; key Down Return; sleep 1; shot "$1-after"
    alive && echo "$1: still running" || { wait $SPARROW; echo "$1: Sparrow ended with code $?"; }; }
new() { fresh http://127.0.0.1:8000/long; key ctrl+p; win Print; }
for try in 1 2; do
    new; sleep 1; at Print 100 96; sleep .5; type http; sleep 1.5; key Return; sleep .5; alive && setup "letters-$try"
done
'
