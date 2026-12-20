#!/bin/zsh
# easy.sh on|off: test data in emu2. on: slow rivals, one lap, everything won. off: the game's own data, as in emu3.
cd "${0:A:h}/../.."; D=emu2/portable/fs/ux0/data/SuperChix76; G=original/game
if [ "$1" = on ]; then for l in AMAZON Desert Frisco england; do cp port/tests/easy-data/$l/*.csv $D/data/levels/$l/; done; cp port/tests/easy-data/gameprgs.bin $D/; cp port/tests/easy-data/menu.bin $D/data/menu/
else for l in AMAZON Desert Frisco england; do cp $G/data/levels/$l/Bots.csv $G/data/levels/$l/Waypnt.csv $D/data/levels/$l/; done
  E=emu3/portable/fs/ux0/data/SuperChix76; cp $E/gameprgs.bin $E/hcgs.ini $E/registry.txt $D/; cp $E/data/menu/menu.bin $D/data/menu/; cp $E/windows/vita-setup.txt $D/windows/; fi
