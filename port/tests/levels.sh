#!/bin/zsh
# levels.sh <levels...>: about a minute on each of these tracks, then the pause menu (emu3, build in build/)
cd "${0:A:h}/.."; for l in $@; do EMU=emu3 LINES_SHOWN=3 ./play.sh level$l 130 < tests/input/level$l.txt > tmp/level$l.out 2>&1; echo "level $l: $(grep -a -c 'script: end' tmp/level$l.log) end, $(grep -a -c -E 'fault|exhaust|NaN' tmp/level$l.log) problems, $(grep -a 'first race' tmp/level$l.log | cut -c1-80)"; done
