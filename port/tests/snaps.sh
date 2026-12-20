#!/bin/zsh
# snaps.sh <tag> [both]: snapshot of the heavy picture with the build in build/, then the cost per function (tmp/<tag>.cost); both: also with translated=1
cd "${0:A:h}/.."; T=$1; B=${BUILD:-build/eboot.bin}; ELF=${ELF:-build/sc76.elf}
cp $B ../emu3/portable/fs/ux0/app/SCHIX0076/eboot.bin
if [ -n "$2" ]; then cp $B ../emu2/portable/fs/ux0/app/SCHIX0076/eboot.bin; tests/easy.sh off
  (KEEP=1 EMU=emu2 CFG="record=snaprec snapshot=800 translated=1" LINES_SHOWN=1 ./play.sh ${T}t 60 < ${SCRIPT:-tests/input/snap.txt} > tmp/${T}t.out 2>&1; mv ../emu2/portable/fs/ux0/data/SuperChix76/snap.bin tmp/${T}t.snap; ../tools/venv/bin/python -I ../scripts/replay.py tmp/${T}t.snap $ELF --top 120 > tmp/${T}t.cost 2>&1; rm -f tmp/${T}t.snap) & fi
KEEP=1 EMU=emu3 CFG="record=snaprec snapshot=800" LINES_SHOWN=1 ./play.sh $T 60 < ${SCRIPT:-tests/input/snap.txt} > tmp/$T.out 2>&1
mv ../emu3/portable/fs/ux0/data/SuperChix76/snap.bin tmp/$T.snap; ../tools/venv/bin/python -I ../scripts/replay.py tmp/$T.snap $ELF --top 160 ${=ARGS} > tmp/$T.cost 2>&1
wait; grep -h "^instructions" tmp/$T.cost tmp/${T}t.cost 2>/dev/null
