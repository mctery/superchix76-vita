#!/bin/zsh
# notice_test.sh <name> <file>...: start the build with these files of the data folder renamed, picture after 9 s, put them back
cd "${0:A:h}/.."; N=$1; shift; E="${PWD:h}/emu2"; D="$E/portable/fs/ux0/data/SuperChix76"; A="$E/portable/fs/ux0/app/SCHIX0076"
pkill -f "$E/Vita3K.app/Contents/MacOS/Vita3K"; sleep 0.3
cp build/eboot.bin "$A/eboot.bin"; : > "$D/sc76.cfg"; rm -f "$D/sc76.log"
for f in "$@"; do mv "$D/$f" "$D/$f.off"; done
P="$PWD"; cd "$E"; ./Vita3K.app/Contents/MacOS/Vita3K --frontend sdl -r SCHIX0076 > portable/run.log 2>&1 &
PID=$!; cd "$P"; sleep 9; W=$(tmp/winlist Vita3K $PID | head -1); screencapture -x -o -l$W "tmp/shots/notice_$N.png"; kill $PID
for f in "$@"; do mv "$D/$f.off" "$D/$f"; done
grep -a -v "gxm: \|cores: " "$D/sc76.log" | tail -6 | cut -c1-220
