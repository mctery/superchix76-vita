# pedata.py <exe> <address>[:f|:q|:x] ...: single values of a PE file's data, as float, 64-bit or hex
import struct, sys
d = open(sys.argv[1], 'rb').read(); pe = struct.unpack_from('<I', d, 0x3c)[0]; n, = struct.unpack_from('<H', d, pe + 6); o, = struct.unpack_from('<H', d, pe + 20); base, = struct.unpack_from('<I', d, pe + 24 + 28)
sec = [struct.unpack_from('<IIII', d, pe + 24 + o + 40 * i + 8) for i in range(n)]
for w in sys.argv[2:]:
    a, _, k = w.partition(':'); a = int(a, 16); r = a - base
    off = next((r - va + ro for vs, va, rs, ro in sec if va <= r < va + rs), None)
    if off is None: print(w, 'not in the file (zero at start)'); continue
    print(hex(a), struct.unpack_from('<f', d, off)[0] if k in ('', 'f') else '%016x' % struct.unpack_from('<Q', d, off)[0] if k == 'q' else '%08x' % struct.unpack_from('<I', d, off)[0])
