#!/bin/zsh
# one.sh <script.txt> <tag> <reference.bin> [seconds]: one run of the build in build/ (EMU, default emu3) against an earlier record
cd "${0:A:h}/.."; E=${EMU:-emu3}; cp build/eboot.bin ../$E/portable/fs/ux0/app/SCHIX0076/eboot.bin
KEEP=1 EMU=$E CFG="record=$2 $CFG" LINES_SHOWN=3 ./play.sh $2 ${4:-100} < $1 > tmp/$2.out 2>&1
mv ../$E/portable/fs/ux0/data/SuperChix76/$2.bin tmp/; grep -h -E "record:|fault|unaligned|exhaust" tmp/$2.log
../tools/venv/bin/python -I ../scripts/compare.py $3 tmp/$2.bin | grep -v "the same in all\|cars off by"
