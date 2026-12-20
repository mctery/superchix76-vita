#!/bin/zsh
# photos.sh <script.txt> <folder> [seconds]: runs a test script in emu3 with the build in build/ (or B=<eboot.bin>) and saves each "shot" of it as
# <folder>/<name>.png, with the 960x544 points the game has drawn: the window without its title, and its round corners filled up
cd "${0:A:h}/.."; E="${PWD:h}/emu3"; C="$E/portable/config.yml"; mkdir -p $2; rm -f tmp/shots/photo_*.png(N)
cp ${B:-build/eboot.bin} "$E/portable/fs/ux0/app/SCHIX0076/eboot.bin"; cp $C tmp/photos.config; sed -i '' 's/^screen-filter: .*/screen-filter: Nearest/' $C
KEEP=1 EMU=emu3 BIG=1 TYPE=png LINES_SHOWN=${LINES_SHOWN:-1} ./play.sh photo ${3:-100} < $1; cp tmp/photos.config $C
../tools/venv/bin/python -I - $2 tmp/shots/photo_*.png(N) <<'P'
import os, sys
import numpy as np
from PIL import Image
for f in sys.argv[2:]:
    a = np.asarray(Image.open(f).convert('RGBA')); h, w = a.shape[:2]; a = a[h - w * 544 // 960:].astype(int); k = w // 960
    a = a[k // 2::k, k // 2::k][:544, :960].copy()                      # one point of each k x k
    for y in range(500, 544):                                          # the corners take the colour of the nearest point above them
        x = np.where(a[y, :, 3] < 255)[0]; a[y, x] = a[y - 1, x]
    Image.fromarray(a[:, :, :3].astype('uint8')).save(os.path.join(sys.argv[1], os.path.basename(f)[6:]), optimize=True); os.remove(f)
P
