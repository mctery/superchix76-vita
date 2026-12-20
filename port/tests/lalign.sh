#!/bin/zsh
# lalign.sh <levels...>: loads each track in emu2 and replays it with the native functions: their time and the accesses the real processor would refuse
cd "${0:A:h}/.."; D=portable/fs/ux0/data/SuperChix76
for l in $@; do sed "s/^level 0/level $l/" tests/input/load0.txt > tmp/load$l.txt
EMU=emu2 CFG="snapshot_state=6 preload=0" LINES_SHOWN=1 ./play.sh snapload$l 60 < tmp/load$l.txt > tmp/snapload$l.out 2>&1; mv ../emu2/$D/snap.bin tmp/load$l.snap; done
cd ..; for l in $@; do tools/venv/bin/python scripts/loadtime.py port/tmp/load$l.snap port/build/sc76.elf --data emu2/$D --until d --top 12 --limit 200 --alignment --save port/tmp/load$l.num > port/tmp/load$l.align 2>&1 & done; wait
for l in $@; do echo "=== level $l"; grep "about\|stopped\|accesses\|times" port/tmp/load$l.align | cut -c1-200; done
