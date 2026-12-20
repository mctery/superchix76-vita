#!/bin/zsh
# rec.sh <emu2|emu3> <eboot.bin> <script.txt> <name> ["settings"]: records every picture of a race with a build, as tmp/<name>.bin (what was drawn,
# for ../scripts/compare.py) and tmp/<name>.us (the time of each picture on this computer). "late=1" tests the helper, see src/port/fastmesh.cpp
cd "${0:A:h}/.."; E=$1; D=../$E/portable/fs/ux0/data/SuperChix76; cp $2 ../$E/portable/fs/ux0/app/SCHIX0076/eboot.bin; rm -f $D/cmp.bin
KEEP=1 EMU=$E CFG="record=cmp $5" LINES_SHOWN=12 ./play.sh $4 170 < $3 > tmp/$4.out 2>&1; mv $D/cmp.bin tmp/$4.bin; mv $D/cmp.us tmp/$4.us; ls -la tmp/$4.bin | awk '{print $5,$9}'
