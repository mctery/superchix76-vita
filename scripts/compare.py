# compare.py <a.bin> <b.bin>: two records of the same test (record=<name> in sc76.cfg, port/src/port/record.cpp), picture by
# picture: where they first differ, and by how much.
import sys
import numpy as np
T = np.dtype([('state', '<u4'), ('clock', '<u4'), ('draws', '<u4'), ('vertices', '<u4'), ('indices', '<u4'), ('cars', '<f4', (8, 6)),
              ('ahead', '<f4', 3), ('steer', '<f4'), ('calls', '<u4'), ('sums', '<f8', 8)])
a, b = (np.fromfile(f, T) for f in sys.argv[1:3]); n = min(len(a), len(b)); print('pictures', len(a), len(b)); a, b = a[:n], b[:n]
race = np.where(a['state'] == 0xf)[0]; print('race from picture', race[0] if len(race) else None, 'to', race[-1] if len(race) else None)


def first(name, differs):
    i = np.where(differs)[0]
    print('%-34s %s' % (name, 'the same in all' if not len(i) else 'first differs at picture %d (state %x), in %d of %d' % (i[0], a['state'][i[0]], len(i), n)))
    return i[0] if len(i) else None


for f in ('state', 'clock', 'draws', 'vertices', 'indices', 'calls'): first(f, a[f] != b[f])
d = np.abs(a['cars'][:, :, :3] - b['cars'][:, :, :3]).max(2)
for e in (0, 1e-4, 1e-3, 1e-2, 0.1, 1): first('a car is more than %g units off' % e, (d > e).any(1))
s = np.abs(a['sums'] - b['sums']) / np.maximum(1, a['vertices'])[:, None]
for k, name in enumerate(('x', 'y', 'z', '1/w', 'u', 'v', 'diffuse', 'specular')):
    for e in ((0, 0.01, 0.5) if k < 2 else (0, 1e-5, 1e-3) if k < 4 else (0, 1e-3, 0.1) if k < 6 else (0, 0.5, 5)): first('vertices: mean %s off by > %g' % (name, e), s[:, k] > e)
for i in list(range(0, n, max(1, n // 12))): print(i, '%x' % a['state'][i], a['draws'][i], b['draws'][i], a['vertices'][i], b['vertices'][i], 'cars off by', ' '.join('%.4f' % v for v in d[i]))
