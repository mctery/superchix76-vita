#!/bin/zsh
# testemu.sh [names...]: makes emulators for tests (emu2 and emu3) out of the user's (emu), silent and with the game's own settings.
# The copies share their files with the original on the disk (APFS) until something changes, so they are made in a moment.
cd "${0:A:h}/.."; [ $# -gt 0 ] || set -- emu2 emu3
for n in $@; do
  [ -e $n ] && { echo "$n is there already"; continue; }
  cp -cR emu $n; D=$n/portable/fs/ux0/data/SuperChix76
  sed -i '' "s#^pref-path: .*#pref-path: $PWD/$n/portable/fs#; s#^audio-volume: .*#audio-volume: 0#" $n/portable/config.yml
  cp original/game/_dir0/hcgs.ini original/game/_dir0/gameprgs.bin $D/; cp original/game/data/menu/menu.bin $D/data/menu/
  echo "made $n"
done
