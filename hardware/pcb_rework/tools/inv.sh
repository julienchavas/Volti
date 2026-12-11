#!/bin/bash
D=/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools
S=$(cat $D/SESSION)
env -u ELECTRON_RUN_AS_NODE /home/jch/.local/opt/easyeda-pro/easyeda-pro invoke --session $S --timeout ${TMO:-300000} --code-file "$1" ${2:+--args "$2"} --no-sandbox --gtk-version=3 > $D/.o.txt 2> $D/.e.txt
head -c ${HC:-6000} $D/.o.txt; echo
grep -v -i -E "gtk|Abandon|^\s*$" $D/.e.txt | tail -5
true
