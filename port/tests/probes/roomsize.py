# How much the pictures of each folder take when they are decoded (three bytes a pixel).
import os, sys, collections
from PIL import Image
D = 'emu2/portable/fs/ux0/data/SuperChix76/data'; s = collections.Counter(); n = collections.Counter()
for d, _, fs in os.walk(D):
    for f in fs:
        if f.lower().endswith(('.jpg', '.jpm')):
            im = Image.open(os.path.join(d, f)); k = d[len(D) + 1:].lower(); s[k] += (im.size[0] * im.size[1] * 3 + 63) & ~63; n[k] += 1
            if im.mode not in ('RGB', 'L'): print('odd', d, f, im.mode)
g = collections.Counter()
for k in s: g[k.split('/')[0] if k.split('/')[0] in ('menu', 'cars', 'overlays') else k] += s[k]
for k, v in sorted(g.items()): print('%-20s %6.2f MB' % (k, v / 1048576))
print({k: n[k] for k in n if not k.startswith('menu/')})
