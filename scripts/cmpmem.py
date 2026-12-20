# cmpmem.py <a> <b> [n]: two dumps of the game's memory (loadtime.py --out), and where they differ: in which of the blocks that the game has allocated (its
# own list at 0x4f1a20: source file, line, what, offset), or outside of them, which is the program's data below 0x500000, stacks and memory that is free.
import sys, bisect, struct, collections
import numpy as np
a, b = (np.fromfile(f, '<u4') for f in sys.argv[1:3]); n = min(len(a), len(b)); show = int(sys.argv[3]) if len(sys.argv) > 3 else 25
def blocks(m):
    at = int(m[0x4f1a20 >> 2]); out = []; raw = m.tobytes()
    while at and at != 0x4f1a20 and len(out) < 300000:
        nxt, back, size, what, source, line, guard = struct.unpack_from('<4I16s2I', raw, at); out.append((at + 40, size, source.split(b'\0')[0].decode('latin-1'), line)); at = nxt
    return sorted(out)
ba, bb = blocks(a), blocks(b); print(len(ba), len(bb), 'blocks,', 'the same ones' if ba == bb else 'NOT the same ones')
d = np.flatnonzero(a[:n] != b[:n]); print(len(d), 'words differ'); starts = [x[0] for x in ba]; seen = collections.OrderedDict()
for i in d:
    at = int(i) * 4; k = bisect.bisect_right(starts, at) - 1
    if k >= 0 and at < ba[k][0] + ba[k][1]: key = '%08x %s:%d, %d bytes' % ba[k][:1] + ()  if False else '%08x %s:%d, %d bytes' % (ba[k][0], ba[k][2], ba[k][3], ba[k][1]); off = at - ba[k][0]
    else: key = 'data of the program' if at < 0x500000 else 'outside, %06xxxx' % (at >> 16) ; off = at
    seen.setdefault(key, []).append((off, int(a[i]), int(b[i])))
for key, v in sorted(seen.items(), key=lambda kv: (kv[0].startswith('outside'), -len(kv[1])))[:show]:
    print('%-58s %6d words: %s' % (key, len(v), '  '.join('+%x %08x %08x' % x for x in v[:4])))
