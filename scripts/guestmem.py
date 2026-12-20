# guestmem.py <snap.bin> <HotChix2.exe> <guest address>[:words[:f]] ...: the game's memory in a snapshot of the port (src/port/snapshot.cpp)
import re, struct, sys
def open_snapshot(path, exe):
    f = open(path, 'rb'); H = struct.unpack('<30I', f.read(120)); chunks = []
    while True:
        b = f.read(8)
        if len(b) < 8: break
        a, n = struct.unpack('<II', b); chunks.append((a, f.read(n)))
    key = open(exe, 'rb').read()[0xb0000:0xb0000 + 256]      # constants of the program, at 0x4b0000
    found = [a + m.start() for a, d in chunks for m in re.finditer(re.escape(key), d)]
    base = next(a for a in found if a % 0x1000 == 0) - 0x4b0000     # the program file's own copy lies anywhere
    def mem(a, n):
        for b, d in chunks:
            if b <= a + base and a + base + n <= b + len(d): return d[a + base - b:a + base - b + n]
    return base, mem, H
if __name__ == '__main__':
    base, mem, H = open_snapshot(sys.argv[1], sys.argv[2])
    print('guest base %08x' % base)
    for w in sys.argv[3:]:
        a, n, k = (w.split(':') + ['1', 'x'])[:3] if w.count(':') < 2 else w.split(':')
        a, n = int(a, 16), int(n)
        for i in range(0, n, 8):
            d = mem(a + 4 * i, 4 * min(8, n - i))
            if d is None: print('%08x not in the snapshot' % (a + 4 * i)); continue
            print('%08x ' % (a + 4 * i), *('%08x' % v if k == 'x' else '%.6g' % v for v in struct.unpack('<%d%s' % (len(d) // 4, 'I' if k == 'x' else 'f'), d)))
