# survey_cmp.py <with.bin> <without.bin>: the same race with and without the flight along the track; picture by picture from the end of the flight
import sys
import numpy as np
T = np.dtype([('state', '<u4'), ('clock', '<u4'), ('draws', '<u4'), ('vertices', '<u4'), ('indices', '<u4'), ('cars', '<f4', (8, 6)), ('ahead', '<f4', 3), ('steer', '<f4'), ('calls', '<u4'), ('sums', '<f8', 8)])
a, b = (np.fromfile(f, T) for f in sys.argv[1:3]); da, db = (int(np.flatnonzero(x['state'] == 0xd)[0]) for x in (a, b)); extra = int((a['state'] == 0xd).sum()) - int((b['state'] == 0xd).sum())
print('pictures', len(a), len(b), 'first in state d', da, db, 'more pictures in state d with the flight:', extra)
for skip in range(max(0, extra - 3), extra + 4):
    x, y = a[da + skip:], b[db:]; n = min(len(x), len(y)); x, y = x[:n], y[:n]
    same = {f: int((x[f] != y[f]).reshape(n, -1).any(1).sum()) for f in ('state', 'draws', 'vertices', 'indices', 'cars', 'steer', 'calls', 'sums')}
    print('offset', skip, 'of', n, 'pictures differ in', same, 'clock offset', sorted(set((x['clock'].astype(int) - y['clock'].astype(int)).tolist()))[:3])
