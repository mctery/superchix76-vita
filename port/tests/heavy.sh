#!/bin/zsh
# heavy.sh <level> [seconds of the race]: the pictures of a race that need the most time. The same race runs in emu2 and emu3 (record=, so it
# is the same in both), and for each picture the shorter time counts. Prints the heaviest ones and how the times are spread.
cd "${0:A:h}/.."; L=$1; S=${2:-60}; D=portable/fs/ux0/data/SuperChix76; tests/easy.sh off
sed "s/^level .*/level $L/; s/^wait 14000/wait ${S}000/" tests/input/rec0s.txt > tmp/heavy$L.txt
one() { cp build/eboot.bin ../$1/portable/fs/ux0/app/SCHIX0076/eboot.bin; KEEP=1 EMU=$1 CFG="record=heavy" LINES_SHOWN=2 ./play.sh heavy$L$1 170 < tmp/heavy$L.txt > tmp/heavy$L$1.out 2>&1
  mv ../$1/$D/heavy.us tmp/heavy$L$1.us; mv ../$1/$D/heavy.bin tmp/heavy$L$1.bin; }
one emu2 & one emu3 & wait
../tools/venv/bin/python -I - $L <<'P'
import sys, numpy as np
l = sys.argv[1]; a, b = (np.fromfile('tmp/heavy%s%s.us' % (l, e), '<u4') for e in ('emu2', 'emu3')); n = min(len(a), len(b)); t = np.minimum(a[:n], b[:n]) / 1000
T = np.dtype([('state', '<u4'), ('clock', '<u4'), ('draws', '<u4'), ('vertices', '<u4'), ('indices', '<u4'), ('cars', '<f4', (8, 6)), ('ahead', '<f4', 3), ('steer', '<f4'), ('calls', '<u4'), ('sums', '<f8', 8)])
r = np.fromfile('tmp/heavy%semu3.bin' % l, T)[:n]; race = np.where(r['state'] == 0xf)[0]; t = t[race]; smooth = np.convolve(t, np.ones(9) / 9, 'same')
print('level %s: %d pictures of the race, %.2f ms on average, 50%% %.2f, 90%% %.2f, 99%% %.2f, longest %.2f' % (l, len(t), t.mean(), *np.percentile(t, (50, 90, 99)), t.max()))
done = []
for i in np.argsort(-smooth):
    if all(abs(i - j) > 60 for j in done): done.append(i)
    if len(done) == 8: break
for i in done: print('  picture %d: %.2f ms (9 around it %.2f), %d draws, %d triangles' % (race[i], t[i], smooth[i], r['draws'][race[i]], r['vertices'][race[i]] // 3))
P
