#!/bin/zsh
# racefunctions.sh: the functions of the game that work with floats and run during a race, for single.txt. Plays four tracks and Cop Chase
# with the counting build (build.py --count), counting only after the start ("forget" in a script).
cd "${0:A:h}/.."; D=portable/fs/ux0/data/SuperChix76; tests/easy.sh off; rm -rf tmp/raceprof; mkdir -p tmp/raceprof
one() { sed 's/^drive on/drive on\nforget/' tests/input/snap$2.txt > tmp/race$2.txt; cp build/count/eboot.bin ../$1/portable/fs/ux0/app/SCHIX0076/eboot.bin; rm -f ../$1/$D/sc76.gcov
  KEEP=1 EMU=$1 LINES_SHOWN=4 ./play.sh race$2 70 < tmp/race$2.txt > tmp/race$2.out 2>&1; mv ../$1/$D/sc76.gcov tmp/race$2.gcov; }
(one emu2 0; one emu2 4; one emu2 c) & (one emu3 2; one emu3 7) & wait
cd tmp/raceprof; for l in 0 2 4 7 c; do ../../../tools/vitasdk/bin/arm-vita-eabi-gcov-tool merge-stream ../race$l.gcov; done; cd ../..; python3 tests/racefunctions.py tmp/raceprof
