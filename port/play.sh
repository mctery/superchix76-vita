#!/bin/zsh
# play.sh <tag> [seconds]: run the installed build in the project's Vita3K with the test script read from standard input
# (commands: src/port/input.cpp). Takes a picture of the window at each "shot", stops at the end of the script.
# CFG="key=value ..." adds settings. It runs in emu2, or in EMU=emu3, never in the one of the user (emu); ../scripts/testemu.sh makes them. KEEP=1 keeps the
# build that is already installed there. Pictures: tmp/shots/<tag>_<name>.png, log: tmp/<tag>.log
HERE="${0:A:h}"; cd "$HERE"; T=${1:-play}; S=${2:-60}; E="${HERE:h}/${EMU:-emu2}"; A="$E/portable/fs/ux0/app/SCHIX0076"; D="$E/portable/fs/ux0/data/SuperChix76"
RUN="$E/Vita3K.app/Contents/MacOS/Vita3K"; pkill -f "$RUN" 2>/dev/null; sleep 0.3
mkdir -p "$A/sce_sys" tmp/shots; [ -x tmp/winlist ] || swiftc -O ../scripts/winlist.swift -o tmp/winlist; [ -n "$KEEP" ] || { cp build/eboot.bin "$A/eboot.bin"; cp build/param.sfo "$A/sce_sys/param.sfo"; L=../livearea; [ -f $L/icon0.png ] || L=assets; cp -R $L/*.png $L/livearea "$A/sce_sys/"; }; rm -f "$D/sc76.log"
cat > "$D/input.txt"; { echo "input_script=input.txt"; for c in ${=CFG}; do echo "$c"; done; } > "$D/sc76.cfg"
cd "$E"; "$RUN" --frontend sdl -r SCHIX0076 > portable/run.log 2>&1 &
P=$!; cd "$HERE"
N=0; END=$((SECONDS+S)); sleep 1
while [ $SECONDS -lt $END ]; do
  sleep 0.15; L=$(grep -a -o 'script: shot .*' "$D/sc76.log" 2>/dev/null | sed -n "$((N+1))p")
  if [ -n "$L" ]; then N=$((N+1)); W=$(tmp/winlist Vita3K $P 2>/dev/null | head -1)
    [ -n "$W" ] && F="tmp/shots/${T}_${L#script: shot }.${TYPE:-jpg}"; [ -n "$W" ] && screencapture -x -o -t ${TYPE:-jpg} -l$W "$F" && { [ -n "$BIG" ] || sips -Z 960 "$F" >/dev/null; } && echo "shot ${L#script: shot }"; fi
  grep -a -q 'script: end' "$D/sc76.log" 2>/dev/null && break
  kill -0 $P 2>/dev/null || { echo "emulator exited"; break; }
done
kill $P 2>/dev/null; cp "$D/sc76.log" "tmp/$T.log"
grep -a -v -E 'gxm: |cores: |self-test|config: |\.bif not opened' "tmp/$T.log" | tail -${LINES_SHOWN:-40} | cut -c1-200
grep -a -E '\|C\||crash|\[fault\]' "$E/portable/run.log" | cut -c1-200 | sort -u | head -5
