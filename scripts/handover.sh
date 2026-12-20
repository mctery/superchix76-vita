#!/bin/zsh
# handover.sh [build]: put the finished build and a clean copy of the game's own files into the user's emulator (emu/), so that
# the next start is a first start: settings, progress and menu choice as installed, no test script, nothing of the tests left.
# With "keep" as second argument the saved settings and progress stay.
setopt null_glob; cd "${0:A:h}/.."; B=${1:-port/build/eboot.bin}; E=emu/portable; A=$E/fs/ux0/app/SCHIX0076; D=$E/fs/ux0/data/SuperChix76
pgrep -f "$PWD/emu/Vita3K.app/Contents/MacOS/Vita3K" >/dev/null && { echo "the emulator is running: close it first"; exit 1; }
mkdir -p $A/sce_sys; cp $B $A/eboot.bin; cp port/build/param.sfo $A/sce_sys/param.sfo; L=livearea; [ -f $L/icon0.png ] || L=port/assets; cp -R $L/*.png $L/livearea $A/sce_sys/
rm -f $D/input.txt $D/audio.raw $D/sc76.log $D/sc76.cfg $D/*.part
if [ "$2" != keep ]; then
  rm -f $D/windows/vita-setup.txt $D/registry.txt $D/disc/*
  cp original/game/_dir0/hcgs.ini original/game/_dir0/gameprgs.bin original/game/_dir0/folder.bin $D/; cp original/game/data/menu/menu.bin $D/data/menu/menu.bin
fi
sed -i '' 's/^audio-volume: .*/audio-volume: 100/' $E/config.yml
cmp $B $A/eboot.bin && echo "installed $(md5 -q $A/eboot.bin), $(grep '^audio-volume' $E/config.yml)"
diff -rq original/game/data $D/data
for f in $D/*(.); do o=original/game/_dir0/${f:t}; [ ${f:t} = d5use.dll ] && o=original/game/_dir0/D5use.dll.file29    # the CD edition's newer one
  [ -f $o ] && ! cmp -s $f $o && echo "not as installed: ${f:t}"; done; echo "game files compared"
