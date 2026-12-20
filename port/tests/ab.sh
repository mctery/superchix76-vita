#!/bin/zsh
# ab.sh <script.txt> <tag> [seconds] [build]: the same test with the translated functions (emu2) and the native ones (emu3) of one build, side by side
cd "${0:A:h}/.."; tests/easy.sh ${EASY:-off}; B=${4:-build/eboot.bin}
CFG="track_survey=1 $CFG"     # the translated functions always show the flight along the track: the native ones have to show it as well
for e in emu2 emu3; do cp $B ../$e/portable/fs/ux0/app/SCHIX0076/eboot.bin; done
(KEEP=1 EMU=emu2 CFG="record=${2}a translated=1 $CFG" LINES_SHOWN=3 ./play.sh ${2}a ${3:-100} < $1 > tmp/${2}a.out 2>&1 &); sleep 0.3
KEEP=1 EMU=emu3 CFG="record=${2}b $CFG" LINES_SHOWN=3 ./play.sh ${2}b ${3:-100} < $1 > tmp/${2}b.out 2>&1
while pgrep -f "play.sh ${2}a " > /dev/null; do sleep 0.5; done
mv ../emu2/portable/fs/ux0/data/SuperChix76/${2}a.bin ../emu3/portable/fs/ux0/data/SuperChix76/${2}b.bin tmp/
grep -h -E "record:|fault|unaligned|exhaust" tmp/${2}a.log tmp/${2}b.log
../tools/venv/bin/python -I ../scripts/compare.py tmp/${2}a.bin tmp/${2}b.bin | grep -v "the same in all"
