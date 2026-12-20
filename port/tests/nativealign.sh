#!/bin/zsh
# nativealign.sh <tracks...>: addresses that the processor of the Vita would not accept, in one picture of each track (0 2 4 7, c: Cop Chase), in the
# game's thread and in the helper, with the build in build/ (emu3)
cd "${0:A:h}/.."; D=../emu3/portable/fs/ux0/data/SuperChix76; cp build/eboot.bin ../emu3/portable/fs/ux0/app/SCHIX0076/eboot.bin
for l in $@; do rm -f $D/snap.bin; KEEP=1 EMU=emu3 CFG="record=snaprec snapshot=800" LINES_SHOWN=1 ./play.sh al$l 60 < tests/input/snap$l.txt > tmp/al$l.out 2>&1
  echo "$l: $(../tools/venv/bin/python -I ../scripts/loadtime.py $D/snap.bin build/sc76.elf --frame --top 1 --alignment | grep -i 'align\|accesses' | tr '\n' ' ')"; done; rm -f $D/snap.bin
