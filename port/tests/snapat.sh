#!/bin/zsh
# snapat.sh <emu2|emu3> <tag> <script.txt> <picture> [elf]: what one picture of a recorded race costs the processor of the Vita, with the build that is
# installed in this emulator and its elf file. heavy.sh finds the pictures worth a look
cd "${0:A:h}/.."; E=$1; T=$2; S=$3; N=$4; ELF=${5:-build/sc76.elf}; D=../$E/portable/fs/ux0/data/SuperChix76
rm -f $D/snap.bin; KEEP=1 EMU=$E CFG="record=snaprec snapshot=$N" LINES_SHOWN=1 ./play.sh $T 110 < $S > tmp/$T.out 2>&1 &
while [ ! -f $D/snap.bin ]; do sleep 0.5; done; until grep -a -q "snapshot: written" $D/sc76.log; do sleep 0.3; done
pkill -f "$E/Vita3K.app/Contents/MacOS/Vita3K"; wait; mv $D/snap.bin tmp/$T.snap
../tools/venv/bin/python -I ../scripts/loadtime.py tmp/$T.snap $ELF --frame --top 80 --save tmp/$T.pkl > tmp/$T.prof 2>&1
echo "$T: $(grep -o 'about.*MHz' tmp/$T.prof), $(grep -o 'waiting for instructions.*' tmp/$T.prof), helper $(grep 'did3d::work$' tmp/$T.prof | awk '{print $2}')"
