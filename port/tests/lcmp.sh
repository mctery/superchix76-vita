#!/bin/zsh
# lcmp.sh <menu|load0> [options]: the loading in tmp/<name>.snap with the native and with the translated functions, at the same time: times, and what differs in
# the pictures handed to the graphics (tests/probes/levels.py) and in the game's memory at the end
cd "${0:A:h}/../.."; N=$1; shift; [ $N = menu ] && { U=5; D=emu3; } || { U=d; D=emu2; }
for M in native translated; do X=; [ $M = translated ] && X=--translated
tools/venv/bin/python scripts/loadtime.py port/tmp/$N.snap port/build/sc76.elf --data $D/portable/fs/ux0/data/SuperChix76 --until $U --top 60 --limit 100 $X --probe port/tests/probes/levels.py --save port/tmp/${N}_$M.num --out port/tmp/${N}_$M.mem "$@" > port/tmp/${N}_$M.out 2>&1 &
done; wait; grep "about\|states\|stopped\|Error" port/tmp/${N}_native.out port/tmp/${N}_translated.out | cut -c1-230
diff port/tmp/${N}_native.levels port/tmp/${N}_translated.levels > port/tmp/${N}.leveldiff; wc -l port/tmp/${N}_native.levels port/tmp/${N}.leveldiff; head -${LINES_SHOWN:-12} port/tmp/${N}.leveldiff | cut -c1-170
