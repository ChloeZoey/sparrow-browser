#!/bin/bash
# GTK's print window used as meant: "Pages per side" on its second page, then a real file. And letters typed into the
# list of printers, after which the other pages must be grey until a printer is chosen again.
. "$(dirname "$0")/monkey-aim.sh"
aim print-use '
fresh http://127.0.0.1:8000/long; key ctrl+p; win Print; sleep 1; at Print 100 96; sleep .5
at Print 140 28; at Print 208 140; sleep .4; key Down Return; sleep 1; shot chosen
at Print 45 28; sleep .5; key alt+p; sleep 5; shot printed; alive && echo "alive after printing"
fresh http://127.0.0.1:8000/long; key ctrl+p; win Print; sleep 1; at Print 100 96; sleep .5; type http; sleep 1.5; key Return; sleep .5; at Print 140 28; sleep .5; shot grey
at Print 45 28; sleep .5; at Print 100 96; sleep .5; at Print 140 28; sleep .5; shot again; alive && echo "alive at the end"
'
