#!/bin/zsh
# lsnap.sh: snapshots of the moments before a track (tmp/load0.snap) and the menu (tmp/menu.snap) are loaded, with the build in build/; for ../scripts/loadtime.py
cd "${0:A:h}/.."; D=portable/fs/ux0/data/SuperChix76
(EMU=emu3 CFG="snapshot_state=5 $CFG" LINES_SHOWN=1 ./play.sh snapmenu 60 < tests/input/start.txt > tmp/snapmenu.out 2>&1; mv ../emu3/$D/snap.bin tmp/menu.snap) &
EMU=emu2 CFG="snapshot_state=6 $CFG" LINES_SHOWN=1 ./play.sh snapload 60 < ${1:-tests/input/load0.txt} > tmp/snapload.out 2>&1; mv ../emu2/$D/snap.bin tmp/load0.snap; wait; ls -la tmp/menu.snap tmp/load0.snap; grep -h "fault\|error" tmp/snapmenu.log tmp/snapload.log | grep -v Semaphore | head
