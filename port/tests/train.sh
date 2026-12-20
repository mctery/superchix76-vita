#!/bin/zsh
# train.sh [levels...]: runs the counting build (build.py --count) on these tracks, half of them in emu2 and half in emu3, and puts the
# counts into build/profile/ for build.py --release. Each track takes about 40 seconds.
cd "${0:A:h}/.."; [ $# -gt 0 ] || set -- 0 2 4 7; tests/easy.sh off; D=portable/fs/ux0/data/SuperChix76; mkdir -p tmp/counts build/profile
one() { cp build/count/eboot.bin ../$1/portable/fs/ux0/app/SCHIX0076/eboot.bin; rm -f ../$1/$D/sc76.gcov*
  KEEP=1 EMU=$1 LINES_SHOWN=4 ./play.sh train$2 ${SECONDS_EACH:-58} < tests/input/train$2.txt > tmp/train$2.out 2>&1; mv ../$1/$D/sc76.gcov tmp/counts/$2.gcov && echo "counted on level $2"; }
run() { e=$1; shift; for l in $@; do one $e $l; done }
a=(); b=(); for l in $@; do if (( $#a <= $#b )); then a+=$l; else b+=$l; fi; done
run emu2 $a & run emu3 $b & wait
rm -f build/profile/*.gcda; cd build/profile; for f in ../../tmp/counts/*.gcov; do ../../../tools/vitasdk/bin/arm-vita-eabi-gcov-tool merge-stream $f || echo "cannot read $f"; done; ls | wc -l
