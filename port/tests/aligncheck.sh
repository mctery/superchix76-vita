#!/bin/zsh
# aligncheck.sh <build made with --check-alignment> <levels or script.txt ...>: reports floats at odd addresses in the functions of aligned.txt, on these
# tracks or in these test scripts. First with the translated functions only, then with the native ones (which leave out some). EMU=emu2 or emu3
cd "${0:A:h}/.."; E=${EMU:-emu3}; cp $1 ../$E/portable/fs/ux0/app/SCHIX0076/eboot.bin; shift
for l in $@; do S=$l; n=${${l:t}%.txt}; C=; [ -f $S ] || { S=tests/input/rec${l}s.txt; C="record=al$l"; }
  for t in ${=MODES:-1 0}; do KEEP=1 EMU=$E CFG="translated=$t $C" LINES_SHOWN=3 ./play.sh align$n$t ${LIMIT:-600} < $S > tmp/align$n$t.out 2>&1
  echo "$n, $([ $t = 1 ] && echo translated || echo native): $(grep -a -c 'script: end' tmp/align$n$t.log) end, $(grep -a -c 'unaligned' tmp/align$n$t.log) unaligned $(grep -a 'unaligned' tmp/align$n$t.log | grep -o 'sub_[0-9a-f]*' | sort | uniq | tr '\n' ' ')"
  rm -f ../$E/portable/fs/ux0/data/SuperChix76/al$l.bin; done; done
