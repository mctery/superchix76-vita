#!/bin/zsh
# film.sh <tag> <text in the log> <pictures>: runs tests/input/film.txt in emu2 and photographs the window as fast as it goes from the moment the text is in the log
cd "${0:A:h}/.."; T=$1; W=$2; N=${3:-14}; L=../emu2/portable/fs/ux0/data/SuperChix76/sc76.log
(EMU=emu2 LINES_SHOWN=2 ./play.sh $T ${S:-60} < ${SCRIPT:-tests/input/film.txt} > tmp/$T.out 2>&1 &); sleep 2; END=$((SECONDS+50))
while [ $SECONDS -lt $END ] && ! grep -a -q "$W" $L 2>/dev/null; do sleep 0.05; done
P=$(pgrep -f "emu2/Vita3K.app/Contents/MacOS/Vita3K" | head -1); I=$(tmp/winlist Vita3K $P 2>/dev/null | head -1)
zmodload zsh/datetime; A=$EPOCHREALTIME
for i in {1..$N}; do screencapture -x -o -t jpg -l$I tmp/shots/${T}_$(printf %02d $i).jpg; printf "%02d %.2f s\n" $i $((EPOCHREALTIME-A)); done
while pgrep -f "play.sh $T " > /dev/null; do sleep 0.3; done
