#!/bin/zsh
# lmem.sh <menu|load0>: the game's memory after the loading in tmp/<name>.snap, with the native and with the translated functions: prints where it differs.
# The JPEG files go through the game's own library in both (tests/probes/samejpeg.py); their pictures are compared by lcmp.sh.
cd "${0:A:h}/../.."; N=$1; shift; [ $N = menu ] && { U=5; D=emu3; } || { U=d; D=emu2; }
for M in native translated; do X=; [ $M = translated ] && X=--translated
tools/venv/bin/python scripts/loadtime.py port/tmp/$N.snap port/build/sc76.elf --data $D/portable/fs/ux0/data/SuperChix76 --until $U --top 10 --limit 100 --clock 7 $X --probe port/tests/probes/samejpeg.py --out port/tmp/${N}_$M.mem "$@" > port/tmp/${N}_$M.mout 2>&1 &
done; wait; grep "about\|stopped\|Error" port/tmp/${N}_native.mout port/tmp/${N}_translated.mout | cut -c1-200; tools/venv/bin/python scripts/cmpmem.py port/tmp/${N}_native.mem port/tmp/${N}_translated.mem 14
