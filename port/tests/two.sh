#!/bin/zsh
# two.sh <script.txt> <tag a> <build a> <tag b> <build b> [seconds]: the same test with two builds side by side (a in emu2, b in emu3, same data)
cd "${0:A:h}/.."; tests/easy.sh off
for e in emu2 emu3; do b=$3; [ $e = emu3 ] && b=$5; cp $b ../$e/portable/fs/ux0/app/SCHIX0076/eboot.bin; done
(KEEP=1 EMU=emu2 CFG="record=$2 $CFG" LINES_SHOWN=3 ./play.sh $2 ${6:-100} < $1 > tmp/$2.out 2>&1 &); sleep 0.3
KEEP=1 EMU=emu3 CFG="record=$4 $CFG" LINES_SHOWN=3 ./play.sh $4 ${6:-100} < $1 > tmp/$4.out 2>&1
while pgrep -f "play.sh $2 " > /dev/null; do sleep 0.5; done
mv ../emu2/portable/fs/ux0/data/SuperChix76/$2.bin ../emu3/portable/fs/ux0/data/SuperChix76/$4.bin tmp/
grep -h -E "record:|fault|unaligned|exhaust" tmp/$2.log tmp/$4.log
../tools/venv/bin/python -I ../scripts/compare.py tmp/$2.bin tmp/$4.bin | grep -v "the same in all"
