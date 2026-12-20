#!/bin/zsh
# frames.sh <tag> [pictures...]: what one heavy picture of each track (0 2 4 7, c: Cop Chase) costs the processor of the Vita, with the build in
# build/: snapshots from emu2 and emu3 (tmp/<tag><n>.snap), run by ../scripts/loadtime.py --frame (tmp/<tag><n>.prof and .pkl)
cd "${0:A:h}/.."; T=$1; shift; [ $# -gt 0 ] || set -- 0 2 4 7 c; D=portable/fs/ux0/data/SuperChix76; tests/easy.sh off
one() { cp build/eboot.bin ../$1/portable/fs/ux0/app/SCHIX0076/eboot.bin; rm -f ../$1/$D/snap.bin
  KEEP=1 EMU=$1 CFG="record=snaprec snapshot=800" LINES_SHOWN=1 ./play.sh $T$2 55 < tests/input/snap$2.txt > tmp/$T$2.out 2>&1; mv ../$1/$D/snap.bin tmp/$T$2.snap
  ../tools/venv/bin/python -I ../scripts/loadtime.py tmp/$T$2.snap build/sc76.elf --frame --top 80 --save tmp/$T$2.pkl > tmp/$T$2.prof 2>&1
  echo "$2: $(grep -o 'about.*MHz' tmp/$T$2.prof), $(grep -o 'waiting for instructions.*' tmp/$T$2.prof), helper $(grep 'did3d::work$' tmp/$T$2.prof | awk '{print $2}')"; }
run() { e=$1; shift; for l in $@; do one $e $l; done }
a=(); b=(); for l in $@; do if (( $#a <= $#b )); then a+=$l; else b+=$l; fi; done
run emu2 $a & run emu3 $b & wait
