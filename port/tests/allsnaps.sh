#!/bin/zsh
# allsnaps.sh: with the build in build/, snapshots before the menu and before each of four tracks are loaded (tmp/menu.snap, tmp/load{0,2,4,7}.snap), for loadtime.py
cd "${0:A:h}/.."; D=portable/fs/ux0/data/SuperChix76; export CFG="preload=0"; for l in 0 2 4 7; do sed "s/^level 0/level $l/" tests/input/load0.txt > tmp/l$l.txt; done
one() { EMU=$1 CFG="snapshot_state=$2 preload=0" LINES_SHOWN=1 ./play.sh s$3 60 < $4 > tmp/s$3.out 2>&1; mv ../$1/$D/snap.bin tmp/$3.snap; }
(one emu2 6 load0 tmp/l0.txt; one emu2 6 load2 tmp/l2.txt; one emu2 5 menu tests/input/start.txt) & (one emu3 6 load4 tmp/l4.txt; one emu3 6 load7 tmp/l7.txt) & wait; ls -la tmp/menu.snap tmp/load[0247].snap
