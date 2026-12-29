. $1/lib.sh; profile dls; rm -f $P/data/sparrow/session $P/dl/* $P/dl/.??*
files() { ls -A $P/dl | cut -c1-50 | tr '\n' ' '; }
start $H2/downloads; pause 10
click() { xdotool mousemove 300 $1 click 1; pause 3; xdotool key Return; pause 3; }
click 135; echo "very long name: $(files)"; click 235; echo "name '../../.bashrc': $(files)"; echo "   outside the folder: $(ls -A $P | tr '\n' ' ')"
click 135; echo "same file twice: $(ls -A $P/dl | cut -c1-20 | tr '\n' ' ')"
rm -f $P/dl/*; ln -s $P/escaped $P/dl/_.._.bashrc; ln -s $P/escaped $P/dl/.bashrc; ln -s $P/escaped $P/dl/bashrc; click 235; echo "over a dangling link: $(files) | written outside: $(ls $P/escaped 2>/dev/null || echo no)"; rm -f $P/dl/.bashrc $P/dl/_.._.bashrc $P/dl/bashrc
xdotool mousemove 300 335 click 1; pause 3; xdotool key Return; pause 2; python3 -I $S/shot.py $S/dl-progress.png; echo "big download started: $(files)"
key ctrl+q; pause 2; python3 -I $S/shot.py $S/dl-quit.png; echo "Ctrl+Q while downloading: alive=$(kill -0 $PID 2>/dev/null && echo yes)"; pause 12; echo "after it finished: alive=$(kill -0 $PID 2>/dev/null && echo yes || echo no) size=$(stat -c %s $P/dl/big*.zip | tr '\n' ' ') $(files)"; stop
