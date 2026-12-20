#!/bin/zsh
# aligncheck.sh <build made with --check-alignment> <levels...>: the translated functions on these tracks (emu2), reports floats at odd addresses
cd "${0:A:h}/.."; cp $1 ../emu2/portable/fs/ux0/app/SCHIX0076/eboot.bin; shift
for l in $@; do KEEP=1 EMU=emu2 CFG="record=al$l translated=1" LINES_SHOWN=3 ./play.sh align$l 200 < tests/input/rec${l}s.txt > tmp/align$l.out 2>&1
  echo "level $l: $(grep -a -c 'script: end' tmp/align$l.log) end, $(grep -a -i -c 'unaligned' tmp/align$l.log) unaligned, $(grep -a 'record:' tmp/align$l.log | tail -1)"; rm -f ../emu2/portable/fs/ux0/data/SuperChix76/al$l.bin; done
