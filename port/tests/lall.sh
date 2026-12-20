#!/bin/zsh
# lall.sh <names...>: for each snapshot of allsnaps.sh: the time of the native functions, what they leave in the game's memory against the translated ones, pictures
cd "${0:A:h}/../.."; for N in $@; do [ $N = menu ] && { U=5; D=emu3; } || { U=d; D=emu3; }; R="tools/venv/bin/python scripts/loadtime.py port/tmp/$N.snap port/build/sc76.elf --data $D/portable/fs/ux0/data/SuperChix76 --until $U --limit 100"
(${=R} --top 60 --probe port/tests/probes/levels.py --save port/tmp/${N}_native.num > port/tmp/${N}_native.out 2>&1; grep "about\|stopped\|Error" port/tmp/${N}_native.out | cut -c1-150) &
(${=R} --top 5 --clock 7 --probe port/tests/probes/samejpeg.py --out port/tmp/${N}_native.mem > port/tmp/${N}_native.mout 2>&1) &
(${=R} --top 5 --clock 7 --probe port/tests/probes/samejpeg.py --translated --out port/tmp/${N}_translated.mem > port/tmp/${N}_translated.mout 2>&1; grep "about\|stopped\|Error" port/tmp/${N}_translated.mout | cut -c1-150) &
wait; echo "--- $N"; tools/venv/bin/python scripts/cmpmem.py port/tmp/${N}_native.mem port/tmp/${N}_translated.mem 30 | grep -v "outside" | cut -c1-150; done
