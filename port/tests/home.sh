#!/bin/zsh
# home.sh [ps|stop] [seconds]: leaves a race for the home screen and comes back, in emu2 with the build in build/. ps presses the emulator's
# PS button, then Cross on "Resume"; stop halts the whole emulator, so that all clocks jump. Pictures tmp/shots/home<way>_{1,2,3}.jpg: the race time must go on.
cd "${0:A:h}/.."; W=${1:-ps}; S=${2:-8}; L=../emu2/portable/fs/ux0/data/SuperChix76/sc76.log; [ -x tmp/presskey ] || swiftc -O ../scripts/presskey.swift -o tmp/presskey
cp build/eboot.bin ../emu2/portable/fs/ux0/app/SCHIX0076/eboot.bin; sed '/^drive on/q' tests/input/train0.txt > tmp/home.txt
printf 'wait 5000\nshot 1\nlog home\nwait 1500\nshot 2\nwait 3000\nshot 3\nwait 4000\nend\n' >> tmp/home.txt; rm -f $L
(KEEP=1 EMU=emu2 LINES_SHOWN=14 ./play.sh home$W 90 < tmp/home.txt > tmp/home$W.out 2>&1) &
until grep -a -q "script: home" $L 2>/dev/null; do sleep 0.1; done; P=$(pgrep -f "emu2/Vita3K.app/Contents/MacOS/Vita3K")
if [ $W = ps ]; then tmp/presskey $P 35; sleep $S; W2=$(tmp/winlist Vita3K $P | head -1); screencapture -x -o -t jpg -l$W2 tmp/shots/homeps_away.jpg; tmp/presskey $P 7; else kill -STOP $P; sleep $S; kill -CONT $P; fi
wait; cat tmp/home$W.out
